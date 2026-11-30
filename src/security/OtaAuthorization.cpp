#include "security/OtaAuthorization.h"

bool parseMasterVersion(const String& text, uint32_t parts[4]) {
    int start = 0;
    for (int field = 0; field < 4; field++) {
        const int dot = field == 3 ? -1 : text.indexOf('.', start);
        const String part = dot < 0 ? text.substring(start)
                                    : text.substring(start, dot);
        if (part.length() == 0) return false;
        for (int i = 0; i < part.length(); i++) {
            if (part[i] < '0' || part[i] > '9') return false;
        }
        parts[field] = (uint32_t)part.toInt();
        if (dot < 0) return field == 3;
        start = dot + 1;
    }
    return false;
}

int compareMasterVersions(const String& a, const String& b) {
    uint32_t left[4] = {};
    uint32_t right[4] = {};
    if (!parseMasterVersion(a, left) || !parseMasterVersion(b, right)) return -1;
    for (int i = 0; i < 4; i++) {
        if (left[i] < right[i]) return -1;
        if (left[i] > right[i]) return 1;
    }
    return 0;
}
