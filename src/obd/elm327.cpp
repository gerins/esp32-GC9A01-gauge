#include "elm327.h"

#include <ctype.h>
#include <string.h>

bool Elm327::command(const char *command, char *response, size_t responseSize, uint32_t timeoutMs) {
    if (stream_ == nullptr || responseSize == 0) return false;
    response[0] = '\0';

    while (stream_->available()) stream_->read();  // Drop anything left from a previous reply
    stream_->print(command);
    stream_->print('\r');

    size_t length = 0;
    const uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (!stream_->available()) {
            vTaskDelay(1);  // Let other tasks run while the car answers
            continue;
        }
        const char c = static_cast<char>(stream_->read());
        if (c == '>') {
            response[length] = '\0';
            return true;
        }
        if (c == ' ' || c == '\0') continue;
        const char stored = (c == '\r') ? '\n' : c;
        if (length + 1 < responseSize) response[length++] = stored;
    }
    response[length] = '\0';
    return false;
}

bool Elm327::setup() {
    char reply[64];
    // ATZ resets the chip and can take about a second.
    if (!command("ATZ", reply, sizeof(reply), 3000)) return false;

    static const char *const kSetup[] = {
        "ATE0",   // No echo of our own commands
        "ATL0",   // No extra linefeeds
        "ATS0",   // No spaces between bytes
        "ATH0",   // No headers
        "ATAT1",  // Normal adaptive timing (the aggressive ATAT2 makes slow K-line ECUs miss replies)
        "ATSP0",  // Detect the protocol automatically (K-line ISO 9141 / KWP2000 on older cars)
    };
    for (const char *cmd : kSetup) {
        if (!command(cmd, reply, sizeof(reply), 1000)) return false;
    }
    return true;
}

bool Elm327::setProtocol(char protocol) {
    char cmd[6] = "ATSP?";
    cmd[4] = protocol;
    char reply[16];
    return command(cmd, reply, sizeof(reply), 1000);
}

Elm327::CarStatus Elm327::detectCar() {
    // First real request: makes the ELM327 run the slow K-line "bus init" and lock the protocol.
    // With no car (or ignition off) the adapter answers "UNABLE TO CONNECT" / "BUS INIT: ERROR".
    // Automatic search through every K-line variant can take 15-20 s on cheap clones.
    if (!command("0100", lastReply_, sizeof(lastReply_), 30000)) {
        // Still searching or stuck: any new command stops the search. If it answers that,
        // the adapter is alive and the car just didn't reply.
        char reply[32];
        strcpy(lastReply_, "(no reply in 30 s)");
        return command("ATI", reply, sizeof(reply), 3000) ? CarStatus::NotAnswering : CarStatus::AdapterSilent;
    }
    uint8_t data[4];
    return elm::parseMode01(lastReply_, 0x00, data, 4) == 4 ? CarStatus::Answering : CarStatus::NotAnswering;
}

namespace elm {
namespace {

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = static_cast<char>(toupper(c));
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Reads one hex byte at `p`. Returns -1 if `p` doesn't start with two hex digits.
int hexByte(const char *p) {
    const int high = hexValue(p[0]);
    const int low = high < 0 ? -1 : hexValue(p[1]);
    return (high < 0 || low < 0) ? -1 : high * 16 + low;
}

}  // namespace

int parseMode01(const char *response, uint8_t pid, uint8_t *out, int maxBytes) {
    char marker[5];
    snprintf(marker, sizeof(marker), "41%02X", pid);
    const char *p = strstr(response, marker);
    if (p == nullptr) return 0;

    p += 4;
    int count = 0;
    while (count < maxBytes) {
        const int value = hexByte(p);
        if (value < 0) break;
        out[count++] = static_cast<uint8_t>(value);
        p += 2;
    }
    return count;
}

bool isNoData(const char *response) {
    return strstr(response, "NODATA") || strstr(response, "NO DATA") || strstr(response, "?") ||
           strstr(response, "UNABLE") || strstr(response, "ERROR");
}

bool parseFirstTroubleCode(const char *response, char *out, size_t outSize) {
    static const char kSystems[] = {'P', 'C', 'B', 'U'};

    // Each reply line is "43" followed by up to three 2-byte codes; 0000 means "empty slot".
    for (const char *line = strstr(response, "43"); line != nullptr; line = strstr(line + 2, "43")) {
        const char *p = line + 2;
        for (int i = 0; i < 3; i++, p += 4) {
            const int a = hexByte(p);
            const int b = a < 0 ? -1 : hexByte(p + 2);
            if (a < 0 || b < 0) break;
            if (a == 0 && b == 0) continue;
            snprintf(out, outSize, "%c%d%X%X%X", kSystems[a >> 6], (a >> 4) & 0x3, a & 0xF, b >> 4, b & 0xF);
            return true;
        }
    }
    return false;
}

}  // namespace elm
