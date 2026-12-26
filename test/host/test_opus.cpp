// Host test for SonoraOpusGenerator (libopus fixed-point + opusfile) vs reference PCM.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>

#ifdef _WIN32
#define strncasecmp _strnicmp
#endif

static uint32_t micros() { return 0; }

class AudioFileSource {
public:
    virtual ~AudioFileSource() = default;
    virtual uint32_t read(void* data, uint32_t len) = 0;
    virtual bool seek(int32_t pos, int dir) = 0;
    virtual bool isOpen() = 0;
    virtual uint32_t getSize() = 0;
    virtual uint32_t getPos() = 0;
    virtual bool loop() { return true; }
};

class AudioOutput {
public:
    enum { LEFTCHANNEL = 0, RIGHTCHANNEL = 1 };
    virtual ~AudioOutput() = default;
    virtual bool begin() { return true; }
    virtual bool ConsumeSample(int16_t sample[2]) = 0;
    virtual bool stop() { return true; }
    virtual bool loop() { return true; }
    virtual bool SetRate(int) { return true; }
    virtual bool SetBitsPerSample(int) { return true; }
    virtual bool SetChannels(int) { return true; }
};

class AudioGenerator {
public:
    virtual ~AudioGenerator() = default;
    virtual bool begin(AudioFileSource* s, AudioOutput* o) = 0;
    virtual bool loop() = 0;
    virtual bool stop() = 0;
    virtual bool isRunning() = 0;
protected:
    AudioFileSource* file = nullptr;
    AudioOutput* output = nullptr;
    int16_t lastSample[2] = {0, 0};
    bool running = false;
};

#include "opus_gen.h"

class MemFileSource : public AudioFileSource {
public:
    std::vector<uint8_t> buf;
    uint32_t pos = 0;
    bool openFile(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        buf.resize((size_t)sz);
        if (sz > 0) fread(buf.data(), 1, (size_t)sz, f);
        fclose(f);
        pos = 0;
        return true;
    }
    uint32_t read(void* data, uint32_t len) override {
        if (pos >= buf.size()) return 0;
        uint32_t avail = (uint32_t)buf.size() - pos;
        uint32_t take = len < avail ? len : avail;
        memcpy(data, buf.data() + pos, take);
        pos += take;
        return take;
    }
    bool seek(int32_t p, int dir) override {
        int64_t np = 0;
        if (dir == SEEK_SET) np = p;
        else if (dir == SEEK_CUR) np = (int64_t)pos + p;
        else if (dir == SEEK_END) np = (int64_t)buf.size() + p;
        else return false;
        if (np < 0) np = 0;
        if (np > (int64_t)buf.size()) np = (int64_t)buf.size();
        pos = (uint32_t)np;
        return true;
    }
    bool isOpen() override { return !buf.empty(); }
    uint32_t getSize() override { return (uint32_t)buf.size(); }
    uint32_t getPos() override { return pos; }
};

class VecAudioOutput : public AudioOutput {
public:
    std::vector<int16_t> samples;
    size_t maxPerLoop = 1024;
    size_t curLoop = 0;
    bool ConsumeSample(int16_t s[2]) override {
        if (curLoop >= maxPerLoop) return false;
        samples.push_back(s[0]);
        samples.push_back(s[1]);
        curLoop++;
        return true;
    }
};

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static bool loadRawPcm(const char* path, std::vector<int16_t>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize((size_t)sz / 2);
    if (sz > 0) fread(out.data(), 2, out.size(), f);
    fclose(f);
    return true;
}

static void testCompare(const char* label, const char* opusPath, const char* refPcmPath,
                        bool expectTags = false, bool testSeek = false) {
    MemFileSource src;
    CHECK(src.openFile(opusPath), label);
    VecAudioOutput out;
    SonoraOpusGenerator gen;
    bool ok = gen.begin(&src, &out);
    CHECK(ok, label);
    if (!ok) return;

    if (expectTags) {
        char t[64] = "", a[64] = "", al[64] = "";
        float rg = 0.0f;
        gen.readTags(t, sizeof(t), a, sizeof(a), al, sizeof(al), &rg);
        CHECK(strcmp(t, "TestTitle") == 0, "opus_tag_title");
        CHECK(strcmp(a, "TestArtist") == 0, "opus_tag_artist");
        CHECK(strcmp(al, "TestAlbum") == 0, "opus_tag_album");
    }

    while (gen.isRunning()) {
        out.curLoop = 0;
        gen.loop();
    }

    std::vector<int16_t> ref;
    CHECK(loadRawPcm(refPcmPath, ref), "load_ref_pcm");
    size_t n = out.samples.size() < ref.size() ? out.samples.size() : ref.size();
    CHECK(n > 0, label);
    double sumSq = 0.0;
    int maxDiff = 0;
    for (size_t i = 0; i < n; i++) {
        int d = abs((int)out.samples[i] - (int)ref[i]);
        if (d > maxDiff) maxDiff = d;
        sumSq += (double)d * (double)d;
    }
    double rmsDiff = n ? sqrt(sumSq / n) : 0.0;
    double limitRms = (strstr(label, "32") != nullptr) ? 120.0 : 12.0; // SILK 32k fixed-point vs float ~ -52 dBFS
    printf("%-12s | frames=%zu ref=%zu rmsDiff=%.2f LSB maxDiff=%d totalMs=%u\n",
           label, out.samples.size() / 2, ref.size() / 2, rmsDiff, maxDiff, gen.totalMs());
    CHECK(rmsDiff < limitRms, label);

    if (testSeek && gen.totalMs() >= 1000) {
        CHECK(gen.seekToMs(500), "opus_seekToMs");
        CHECK(gen.seekDeltaMs(-250), "opus_seekDeltaMs_back");
        out.curLoop = 0;
        gen.loop();
        CHECK(gen.elapsedMs() >= 200 && gen.elapsedMs() <= 450, "opus_elapsed_after_seek");
    }
    gen.stop();
}

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    std::string dir = argv[1];
    testCompare("mono",       (dir + "/mono.opus").c_str(),   (dir + "/mono.pcm").c_str());
    testCompare("stereo_128", (dir + "/st128.opus").c_str(),  (dir + "/st128.pcm").c_str(), true, true);
    testCompare("stereo_32",  (dir + "/st32.opus").c_str(),   (dir + "/st32.pcm").c_str());
    testCompare("quiet",      (dir + "/quiet.opus").c_str(),  (dir + "/quiet.pcm").c_str());
    testCompare("loud",       (dir + "/loud.opus").c_str(),   (dir + "/loud.pcm").c_str());
    testCompare("short",      (dir + "/short.opus").c_str(),  (dir + "/short.pcm").c_str());

    // Truncated file: must decode cleanly until EOF without hanging or crashing
    {
        MemFileSource src;
        CHECK(src.openFile((dir + "/trunc.opus").c_str()), "open_trunc");
        VecAudioOutput out;
        SonoraOpusGenerator gen;
        if (gen.begin(&src, &out)) {
            int guard = 0;
            while (gen.isRunning() && guard++ < 5000) { out.curLoop = 0; gen.loop(); }
            CHECK(!gen.isRunning(), "trunc_stops_cleanly");
            gen.stop();
        }
        printf("%-12s | frames=%zu (stopped cleanly)\n", "truncated", out.samples.size() / 2);
    }

    // Damaged / garbage file: begin() must fail cleanly without hanging or crashing
    {
        MemFileSource src;
        CHECK(src.openFile((dir + "/damaged.opus").c_str()), "open_damaged");
        VecAudioOutput out;
        SonoraOpusGenerator gen;
        bool ok = gen.begin(&src, &out);
        CHECK(!ok, "damaged_rejected_cleanly");
        gen.stop();
        printf("%-12s | rejected cleanly (ok=%d)\n", "damaged", ok ? 1 : 0);
    }

    printf(fails ? "%d FAILED\n" : "ALL OPUS TESTS PASS\n", fails);
    return fails ? 1 : 0;
}
