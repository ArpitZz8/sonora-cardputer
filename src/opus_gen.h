#pragma once
#include <AudioGenerator.h>
#include "opusfile/opusfile.h"
#include <string.h>
#include <stdlib.h>

class SonoraOpusGenerator : public AudioGenerator {
public:
    SonoraOpusGenerator() = default;
    ~SonoraOpusGenerator() override { stop(); }

    bool begin(AudioFileSource* source, AudioOutput* output) override {
        if (!source || !output || !source->isOpen()) return false;
        file = source;
        this->output = output;
        if (!buff) {
            buff = (int16_t*)malloc(OPUS_BUFF * sizeof(int16_t));
            if (!buff) return false;
        }
        of = op_open_callbacks((void*)this, &cb, nullptr, 0, nullptr);
        if (!of) {
            free(buff);
            buff = nullptr;
            return false;
        }
        buffPtr = 0;
        buffLen = 0;
        samplePending = false;
        lastSample[0] = lastSample[1] = 0;
        output->begin();
        output->SetRate(48000);
        output->SetBitsPerSample(16);
        output->SetChannels(2);
        running = true;
        return true;
    }

    bool loop() override {
        if (!running) goto done;
        if (samplePending) {
            if (!output->ConsumeSample(lastSample)) goto done;
            samplePending = false;
        }
        do {
            if (buffPtr == buffLen) {
                uint32_t t0 = micros();
                int ret = op_read_stereo(of, (opus_int16*)buff, OPUS_BUFF);
                uint32_t dt = micros() - t0;
                if (ret == OP_HOLE) continue;
                if (ret <= 0) {
                    running = false;
                    goto done;
                }
                lastDecodeUs = dt;
                lastBudgetUs = (uint32_t)(((uint64_t)ret * 1000000ULL) / 48000ULL);
                buffPtr = 0;
                buffLen = (uint32_t)(ret * 2);
            }
            lastSample[AudioOutput::LEFTCHANNEL]  = buff[buffPtr];
            lastSample[AudioOutput::RIGHTCHANNEL] = buff[buffPtr + 1];
            buffPtr += 2;
            samplePending = true;
            if (!output->ConsumeSample(lastSample)) goto done;
            samplePending = false;
        } while (running);
    done:
        file->loop();
        output->loop();
        return running;
    }

    bool stop() override {
        if (of) { op_free(of); of = nullptr; }
        if (buff) { free(buff); buff = nullptr; }
        running = false;
        if (output) output->stop();
        return true;
    }

    bool isRunning() override { return running; }

    uint32_t totalMs() const {
        if (!of) return 0;
        ogg_int64_t tot = op_pcm_total(of, -1);
        return (tot > 0) ? (uint32_t)(tot / 48) : 0;
    }

    uint32_t elapsedMs() const {
        if (!of) return 0;
        ogg_int64_t pos = op_pcm_tell(of);
        return (pos > 0) ? (uint32_t)(pos / 48) : 0;
    }

    bool seekDeltaMs(int32_t deltaMs) {
        if (!of) return false;
        ogg_int64_t tot = op_pcm_total(of, -1);
        if (tot <= 0) return false;
        ogg_int64_t cur = op_pcm_tell(of);
        if (cur < 0) cur = 0;
        ogg_int64_t target = cur + (ogg_int64_t)deltaMs * 48;
        if (target < 0) target = 0;
        if (target >= tot) target = tot - 1;
        buffPtr = buffLen = 0;
        samplePending = false;
        return op_pcm_seek(of, target) == 0;
    }

    bool seekToMs(uint32_t ms) {
        if (!of) return false;
        ogg_int64_t tot = op_pcm_total(of, -1);
        if (tot <= 0) return false;
        ogg_int64_t target = (ogg_int64_t)ms * 48;
        if (target >= tot) target = tot - 1;
        buffPtr = buffLen = 0;
        samplePending = false;
        return op_pcm_seek(of, target) == 0;
    }

    uint32_t lastFrameDecodeUs() const { return lastDecodeUs; }
    uint32_t lastFrameBudgetUs() const { return lastBudgetUs; }

    template <typename CanvasT>
    bool drawCoverArt(CanvasT* dst, int sz) {
        if (!of || !dst) return false;
        const OpusTags* tags = op_tags(of, -1);
        if (!tags) return false;
        for (int i = 0; i < tags->comments; i++) {
            const char* c = tags->user_comments[i];
            int len = tags->comment_lengths[i];
            if (!c || len <= 23 || strncasecmp(c, "METADATA_BLOCK_PICTURE=", 23) != 0) continue;
            OpusPictureTag pic;
            opus_picture_tag_init(&pic);
            if (opus_picture_tag_parse(&pic, c) == 0) {
                bool ok = false;
                if (pic.format == OP_PIC_FORMAT_JPEG && pic.data && pic.data_length > 0 && pic.data_length <= 40960) {
                    ok = dst->drawJpg(pic.data, pic.data_length, 0, 0, sz, sz, 0, 0, 0.0f, 0.0f);
                } else if (pic.format == OP_PIC_FORMAT_PNG && pic.data && pic.data_length > 0 && pic.data_length <= 40960) {
                    ok = dst->drawPng(pic.data, pic.data_length, 0, 0, sz, sz, 0, 0, 0.0f, 0.0f);
                }
                opus_picture_tag_clear(&pic);
                if (ok) return true;
            } else {
                opus_picture_tag_clear(&pic);
            }
        }
        return false;
    }

    void readTags(char* title, size_t tLen, char* artist, size_t aLen, char* album, size_t alLen, float* rgGainDb = nullptr) {
        if (!of) return;
        const OpusTags* tags = op_tags(of, -1);
        if (!tags) return;
        for (int i = 0; i < tags->comments; i++) {
            const char* c = tags->user_comments[i];
            int len = tags->comment_lengths[i];
            if (!c || len <= 0) continue;
            auto copyTag = [&](const char* key, char* dst, size_t dstLen) {
                size_t kl = strlen(key);
                if ((size_t)len > kl && strncasecmp(c, key, kl) == 0) {
                    size_t vlen = (size_t)len - kl;
                    if (vlen >= dstLen) vlen = dstLen - 1;
                    memcpy(dst, c + kl, vlen);
                    dst[vlen] = '\0';
                }
            };
            copyTag("TITLE=", title, tLen);
            copyTag("ARTIST=", artist, aLen);
            copyTag("ALBUM=", album, alLen);
            if (rgGainDb) {
                if (len > 22 && strncasecmp(c, "REPLAYGAIN_TRACK_GAIN=", 22) == 0) {
                    *rgGainDb = strtof(c + 22, nullptr);
                } else if (len > 16 && strncasecmp(c, "R128_TRACK_GAIN=", 16) == 0) {
                    // R128_TRACK_GAIN is Q7.8 dB relative to -23 LUFS (+5 dB vs RG -18 LUFS)
                    *rgGainDb = (strtof(c + 16, nullptr) / 256.0f) + 5.0f;
                }
            }
        }
    }

private:
    static int OPUS_read(void* s, unsigned char* p, int n) { return static_cast<SonoraOpusGenerator*>(s)->read_cb(p, n); }
    static int OPUS_seek(void* s, opus_int64 o, int w)     { return static_cast<SonoraOpusGenerator*>(s)->seek_cb(o, w); }
    static opus_int64 OPUS_tell(void* s)                  { return static_cast<SonoraOpusGenerator*>(s)->tell_cb(); }
    static int OPUS_close(void* s)                        { (void)s; return 0; }

    int read_cb(unsigned char* p, int n) {
        if (n <= 0) return 0;
        uint32_t r = file->read(p, (uint32_t)n);
        if (r == 0) return (file->getPos() >= file->getSize()) ? 0 : -1;
        return (int)r;
    }
    int seek_cb(opus_int64 o, int w) {
        return file->seek((int32_t)o, w) ? 0 : -1;
    }
    opus_int64 tell_cb() {
        return (opus_int64)file->getPos();
    }

    static const int OPUS_BUFF = 1024;
    OpusFileCallbacks cb = { OPUS_read, OPUS_seek, OPUS_tell, OPUS_close };
    OggOpusFile* of = nullptr;
    int16_t* buff = nullptr;
    uint32_t buffPtr = 0;
    uint32_t buffLen = 0;
    uint32_t lastDecodeUs = 0;
    uint32_t lastBudgetUs = 0;
    bool     samplePending = false;
};
