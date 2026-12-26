#pragma once

#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace therm {

struct ThermState {
    bool running = true;
    std::string ctrl = "PID";
    std::string topology = "2HC";
    std::string outType = "PWM";
    std::string src = "NTC";
    std::string prog = "OFF";
    std::string fault = "NONE";
    double tempC = 24.0;
    double spC = 35.0;
    double out1 = 0.0;
    double out2 = 0.0;
    int p1 = 0;
    int p2 = 0;
    bool act = false;
    bool blk = false;
    double pTerm = 0.0;
    double iTerm = 0.0;
    double dTerm = 0.0;
    int adc1 = 512;
    int64_t tMs = 0;
    int vccMv = 5000;
    double mcuTempC = 25.0;
    int adc8 = 292;
    std::string rtcStr = "-";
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
    bool allDig = true;
    for (char c : s) if (!std::isdigit(static_cast<unsigned char>(c))) { allDig = false; break; }
    if (allDig) return "COM" + s;
    if (s.size() > 3 &&
        std::tolower(static_cast<unsigned char>(s[0])) == 'c' &&
        std::tolower(static_cast<unsigned char>(s[1])) == 'o' &&
        std::tolower(static_cast<unsigned char>(s[2])) == 'm') {
        bool restDig = true;
        for (size_t i = 3; i < s.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(s[i]))) { restDig = false; break; }
        if (restDig) return "COM" + s.substr(3);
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

inline bool kvStr(const std::string &tok, const std::string &pref, std::string &out) {
    if (tok.rfind(pref, 0) != 0) return false;
    out = tok.substr(pref.size());
    return !out.empty();
}

inline bool kvInt(const std::string &tok, const std::string &pref, int64_t &out) {
    std::string v;
    if (!kvStr(tok, pref, v)) return false;
    try { out = std::stoll(v); return true; } catch (...) { return false; }
}

inline bool kvDbl(const std::string &tok, const std::string &pref, double &out) {
    std::string v;
    if (!kvStr(tok, pref, v)) return false;
    try { out = std::stod(v); return true; } catch (...) { return false; }
}

inline bool parseState(const std::string &line, ThermState &st) {
    auto t = splitWs(trim(line));
    if (t.size() != 21 || t[0] != "STATE") return false;
    std::string src, prog, flt;
    double temp = 0, sp = 0, o1 = 0, o2 = 0, pt = 0, it = 0, dt = 0;
    int64_t p1 = 0, p2 = 0, act = 0, blk = 0, adc = 0, ms = 0;

    if (!kvStr(t[5], "SRC=", src) || !kvStr(t[6], "PROG=", prog) || !kvStr(t[7], "FLT=", flt)) return false;
    if (!kvDbl(t[8], "TEMP=", temp) || !kvDbl(t[9], "SP=", sp)) return false;
    if (!kvDbl(t[10], "OUT1=", o1) || !kvDbl(t[11], "OUT2=", o2)) return false;
    if (!kvInt(t[12], "P1=", p1) || !kvInt(t[13], "P2=", p2)) return false;
    if (!kvInt(t[14], "ACT=", act) || !kvInt(t[15], "BLK=", blk)) return false;
    if (!kvDbl(t[16], "P=", pt) || !kvDbl(t[17], "I=", it) || !kvDbl(t[18], "D=", dt)) return false;
    if (!kvInt(t[19], "ADC=", adc) || !kvInt(t[20], "T=", ms)) return false;

    st.running = (t[1] == "RUN");
    st.ctrl = t[2];
    st.topology = t[3];
    st.outType = t[4];
    st.src = src;
    st.prog = prog;
    st.fault = flt;
    st.tempC = temp;
    st.spC = sp;
    st.out1 = o1;
    st.out2 = o2;
    st.p1 = static_cast<int>(p1);
    st.p2 = static_cast<int>(p2);
    st.act = (act != 0);
    st.blk = (blk != 0);
    st.pTerm = pt;
    st.iTerm = it;
    st.dTerm = dt;
    st.adc1 = static_cast<int>(adc);
    st.tMs = ms;
    return true;
}

inline bool parseDiag(const std::string &line, ThermState &st) {
    auto t = splitWs(trim(line));
    if (t.size() < 15 || t[0] != "DIAG") return false;
    std::string vccS, mcuS;
    if (!kvStr(t[1], "VCC=", vccS) || !kvStr(t[2], "MCUT=", mcuS)) return false;
    try {
        st.vccMv = std::stoi(vccS);
        st.mcuTempC = std::stod(mcuS);
    } catch (...) { return false; }
    for (size_t i = 3; i < t.size(); ++i) {
        int64_t iv = 0;
        std::string sv;
        if (kvInt(t[i], "ADC8=", iv)) st.adc8 = static_cast<int>(iv);
        else if (kvInt(t[i], "ADC1=", iv)) st.adc1 = static_cast<int>(iv);
        else if (kvStr(t[i], "RTC=", sv)) st.rtcStr = sv;
    }
    return true;
}

} // namespace therm
