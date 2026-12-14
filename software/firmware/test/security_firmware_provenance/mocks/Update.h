#pragma once
// Flash writer stand-in that records what an install did.
#include <cstddef>
#include <vector>

constexpr int U_FLASH = 0;
constexpr int U_SPIFFS = 100;

struct UpdateMock {
    bool beginOk = true, writeOk = true, endOk = true;
    int beginCalls = 0, abortCalls = 0, endCalls = 0, command = -1;
    std::vector<unsigned char> staged;
    bool begin(size_t, int updateCommand) {
        ++beginCalls;
        command = updateCommand;
        return beginOk;
    }
    size_t write(unsigned char *data, size_t size) {
        if (!writeOk) return 0;
        staged.insert(staged.end(), data, data + size);
        return size;
    }
    void abort() {
        ++abortCalls;
        staged.clear();
    }
    bool end(bool) {
        ++endCalls;
        return endOk;
    }
};
inline UpdateMock Update;
