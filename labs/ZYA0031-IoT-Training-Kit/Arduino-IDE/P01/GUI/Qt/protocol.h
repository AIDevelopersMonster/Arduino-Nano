#pragma once

#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace traffic {

struct DeviceState {
    std::string engine = "TICK";
    std::string mode = "AUTO";
    std::string phase = "UNKNOWN";
    std::string bits = "000";
    int cntCur = 0;
    int cntTgt = 0;
    int ocr1a = 0;
    int baseMs = 1000;
    int rG = 4, rY = 2, rR = 2, rRY = 1;
    int blinkPairs = 3;
    int blinkMs = 400;
    std::string inputMode = "IRQ";
    int64_t raw = 0, ign = 0, acc = 0, drop = 0, tMs = 0;
};

inline std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string normalizePort(const std::string &raw) {
    std::string s = trim(raw);
    if (s.empty()) return "";
    bool allDigits = true;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { allDigits = false; break; }
    }
    if (allDigits) return "COM" + s;
    if (s.size() > 3 &&
        std::tolower(static_cast<unsigned char>(s[0])) == 'c' &&
        std::tolower(static_cast<unsigned char>(s[1])) == 'o' &&
        std::tolower(static_cast<unsigned char>(s[2])) == 'm') {
        bool restDigits = true;
        for (size_t i = 3; i < s.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(s[i]))) { restDigits = false; break; }
        }
        if (restDigits) return "COM" + s.substr(3);
    }
    return s;
}

inline std::vector<std::string> splitWs(const std::string &s) {
    std::istringstream iss(s);
    std::vector<std::string> out;
    std::string tok;
    while (iss >> tok) out.push_back(tok);
    return out;
}

inline bool parseKvInt(const std::string &tok, const std::string &prefix, int64_t &out) {
    if (tok.rfind(prefix, 0) != 0) return false;
    try {
        out = std::stoll(tok.substr(prefix.size()));
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parseSlashPair(const std::string &tok, int &a, int &b) {
    size_t pos = tok.find('/');
    if (pos == std::string::npos) return false;
    try {
        a = std::stoi(tok.substr(0, pos));
        b = std::stoi(tok.substr(pos + 1));
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parseBits3(const std::string &b) {
    return b.size() == 3 &&
           (b[0] == '0' || b[0] == '1') &&
           (b[1] == '0' || b[1] == '1') &&
           (b[2] == '0' || b[2] == '1');
}

inline bool parseState(const std::string &line, DeviceState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 16 || tok[0] != "STATE") return false;
    if (tok[1] != "TICK" && tok[1] != "DIRECT") return false;
    if (!parseBits3(tok[4])) return false;

    int cc = 0, ct = 0;
    if (tok[5].rfind("CNT=", 0) != 0 || !parseSlashPair(tok[5].substr(4), cc, ct)) return false;

    int64_t ocr = 0, base = 0, raw = 0, ign = 0, acc = 0, drop = 0, tMs = 0;
    if (!parseKvInt(tok[6], "OCR1A=", ocr)) return false;
    if (!parseKvInt(tok[7], "BASE=", base)) return false;
    if (tok[8].rfind("R=", 0) != 0) return false;
    int rg = 0, ry = 0, rr = 0, rry = 0;
    {
        std::istringstream rs(tok[8].substr(2));
        char c1, c2, c3;
        if (!(rs >> rg >> c1 >> ry >> c2 >> rr >> c3 >> rry) || c1 != ':' || c2 != ':' || c3 != ':')
            return false;
    }
    if (tok[9].rfind("BLINK=", 0) != 0) return false;
    int bp = 0, bm = 0;
    {
        std::istringstream bs(tok[9].substr(6));
        char cx;
        if (!(bs >> bp >> cx >> bm) || cx != 'x') return false;
    }
    if (tok[10] != "IRQ" && tok[10] != "POLL") return false;
    if (!parseKvInt(tok[11], "RAW=", raw)) return false;
    if (!parseKvInt(tok[12], "IGN=", ign)) return false;
    if (!parseKvInt(tok[13], "ACC=", acc)) return false;
    if (!parseKvInt(tok[14], "DROP=", drop)) return false;
    if (!parseKvInt(tok[15], "T=", tMs)) return false;

    st.engine = tok[1];
    st.mode = tok[2];
    st.phase = tok[3];
    st.bits = tok[4];
    st.cntCur = cc;
    st.cntTgt = ct;
    st.ocr1a = static_cast<int>(ocr);
    st.baseMs = static_cast<int>(base);
    st.rG = rg; st.rY = ry; st.rR = rr; st.rRY = rry;
    st.blinkPairs = bp; st.blinkMs = bm;
    st.inputMode = tok[10];
    st.raw = raw; st.ign = ign; st.acc = acc; st.drop = drop; st.tMs = tMs;
    return true;
}

inline bool parseEv(const std::string &line, DeviceState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 6 || tok[0] != "EV") return false;
    if (!parseBits3(tok[2])) return false;
    int step = 0, tgt = 0;
    if (tok[3].rfind("STEP=", 0) != 0 || !parseSlashPair(tok[3].substr(5), step, tgt)) return false;
    int64_t ocr = 0, tMs = 0;
    if (!parseKvInt(tok[4], "OCR1A=", ocr) || !parseKvInt(tok[5], "T=", tMs)) return false;
    st.phase = tok[1];
    st.bits = tok[2];
    st.cntCur = step;
    st.cntTgt = tgt;
    st.ocr1a = static_cast<int>(ocr);
    st.tMs = tMs;
    return true;
}

inline bool parseBounce(const std::string &line, DeviceState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 5 || tok[0] != "BOUNCE") return false;
    int64_t raw = 0, ign = 0;
    if (!parseKvInt(tok[1], "RAW=", raw) || !parseKvInt(tok[2], "IGN=", ign)) return false;
    st.raw = raw; st.ign = ign;
    return true;
}

inline bool calcPreview(const std::string &eng, int baseMs, int g, int y, int r, int ry, std::string &out) {
    if (baseMs < 10 || baseMs > 1000) { out = "BASE must be 10..1000 ms"; return false; }
    int arr[4] = {g, y, r, ry};
    const char *nm[4] = {"G", "Y", "R", "RY"};
    for (int i = 0; i < 4; ++i) {
        if (arr[i] < 1 || arr[i] > 255) { out = "RATIO must be 1..255"; return false; }
    }
    std::ostringstream oss;
    if (eng == "TICK") {
        long ocr = (62500L * baseMs + 500L) / 1000L - 1L;
        long total = static_cast<long>(g + y + r + ry) * baseMs;
        oss << "TICK /256 | OCR1A=" << ocr << " | G=" << g * baseMs << ", Y=" << y * baseMs
            << ", R=" << r * baseMs << ", RY=" << ry * baseMs << " ms | sum=" << total << " ms";
        out = oss.str();
        return true;
    }
    oss << "DIRECT /1024 | ";
    long total = 0;
    for (int i = 0; i < 4; ++i) {
        long ms = static_cast<long>(arr[i]) * baseMs;
        if (ms > 4194L) {
            std::ostringstream es;
            es << "DIRECT overflow: " << nm[i] << "=" << ms << " ms > 4194 ms";
            out = es.str();
            return false;
        }
        long ocr = (15625L * ms + 500L) / 1000L - 1L;
        total += ms;
        if (i > 0) oss << ", ";
        oss << nm[i] << "=" << ms << " ms (OCR1A=" << ocr << ")";
    }
    oss << " | sum=" << total << " ms";
    out = oss.str();
    return true;
}

} // namespace traffic
