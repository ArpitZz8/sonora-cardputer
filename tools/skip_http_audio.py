Import("env")

def skip_unused_http(node):
    name = str(node)
    if "AudioFileSourceHTTPStream" in name or "AudioFileSourceICYStream" in name:
        return None
    return node

env.AddBuildMiddleware(skip_unused_http)
