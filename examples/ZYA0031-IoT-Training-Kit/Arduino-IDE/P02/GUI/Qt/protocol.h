#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace night {

struct NightState {
    std::string opMode = "SMART";
    std::string runState = "DAY_AUTO";
    std::string phase = "UNKNOWN";
    std::string bits = "000";
    std::string sleepType = "PWRDOWN";
    std::string policy = "AND";
    bool isNight = false;
    bool isDark = false;
    bool rtcNight = false;
    int rawLdr = 0;
    int ldrVal = 0;
    int simLdr = -1;
    int thDark = 300;
    int thLight = 450;
    std::string rtcStatus = "UNKNOWN";
    std::string rtcDate = "----";
    std::string rtcStr = "----";
    int simHour = -1;
    int winStart = 22;
    int winEnd = 6;
    int cycDone = 0;
    int cycTarget = 2;
    int baseMs = 1000;
    bool beepEn = false;
    int64_t wdtCnt = 0;
    int64_t wakesCnt = 0;
    int64_t tMs = 0;
    bool sleeping = false;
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

inline bool parseKvStr(const std::string &tok, const std::string &prefix, std::string &out) {
    if (tok.rfind(prefix, 0) != 0) return false;
    out = tok.substr(prefix.size());
    return !out.empty();
}

inline bool parsePair(const std::string &s, char sep, int &a, int &b) {
    size_t pos = s.find(sep);
    if (pos == std::string::npos) return false;
    try {
        a = std::stoi(s.substr(0, pos));
        b = std::stoi(s.substr(pos + 1));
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

inline bool calcLdrThresholds(int darkSample, int lightSample, int &thDark, int &thLight, std::string &msg) {
    if (darkSample < 0 || darkSample > 1023 || lightSample < 0 || lightSample > 1023) {
        msg = "ADC values must be in 0..1023";
        return false;
    }
    if (lightSample - darkSample < 20) {
        msg = "Difference between Dark and Light must be >= 20";
        return false;
    }
    double span = static_cast<double>(lightSample - darkSample);
    thDark = static_cast<int>(std::lround(darkSample + span * 0.35));
    thLight = static_cast<int>(std::lround(darkSample + span * 0.65));
    if (thDark < 0) thDark = 0;
    if (thDark > 1022) thDark = 1022;
    if (thLight <= thDark) thLight = thDark + 1;
    if (thLight > 1023) thLight = 1023;
    std::ostringstream oss;
    oss << "DARK <= " << thDark << ", LIGHT >= " << thLight;
    msg = oss.str();
    return true;
}

inline bool parseState(const std::string &line, NightState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 20 || tok[0] != "STATE") return false;
    if (!parseBits3(tok[4])) return false;

    std::string slp, pol, thS, rtcS, winS, cycS;
    int64_t nightV = 0, darkV = 0, rtcnV = 0, ldrV = 0, baseV = 0, beepV = 0, wdtV = 0, wakesV = 0, tV = 0;
    int thD = 0, thL = 0, w1 = 0, w2 = 0, c1 = 0, c2 = 0;

    if (!parseKvStr(tok[5], "SLP=", slp)) return false;
    if (!parseKvStr(tok[6], "POL=", pol)) return false;
    if (!parseKvInt(tok[7], "NIGHT=", nightV)) return false;
    if (!parseKvInt(tok[8], "DARK=", darkV)) return false;
    if (!parseKvInt(tok[9], "RTCN=", rtcnV)) return false;
    if (!parseKvInt(tok[10], "LDR=", ldrV)) return false;
    if (!parseKvStr(tok[11], "TH=", thS) || !parsePair(thS, '/', thD, thL)) return false;
    if (!parseKvStr(tok[12], "RTC=", rtcS)) return false;
    if (!parseKvStr(tok[13], "WIN=", winS) || !parsePair(winS, '-', w1, w2)) return false;
    if (!parseKvStr(tok[14], "CYC=", cycS) || !parsePair(cycS, '/', c1, c2)) return false;
    if (!parseKvInt(tok[15], "BASE=", baseV)) return false;
    if (!parseKvInt(tok[16], "BEEP=", beepV)) return false;
    if (!parseKvInt(tok[17], "WDT=", wdtV)) return false;
    if (!parseKvInt(tok[18], "WAKES=", wakesV)) return false;
    if (!parseKvInt(tok[19], "T=", tV)) return false;

    st.sleeping = false;
    st.opMode = tok[1];
    st.runState = tok[2];
    st.phase = tok[3];
    st.bits = tok[4];
    st.sleepType = slp;
    st.policy = pol;
    st.isNight = (nightV != 0);
    st.isDark = (darkV != 0);
    st.rtcNight = (rtcnV != 0);
    st.ldrVal = static_cast<int>(ldrV);
    if (st.rawLdr == 0) st.rawLdr = st.ldrVal;
    st.thDark = thD;
    st.thLight = thL;
    st.rtcStr = rtcS;
    st.winStart = w1;
    st.winEnd = w2;
    st.cycDone = c1;
    st.cycTarget = c2;
    st.baseMs = static_cast<int>(baseV);
    st.beepEn = (beepV != 0);
    st.wdtCnt = wdtV;
    st.wakesCnt = wakesV;
    st.tMs = tV;
    return true;
}

inline bool parseSensor(const std::string &line, NightState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 15 || tok[0] != "SENSOR") return false;

    int64_t rawV = 0, ldrV = 0, simL = -1, darkV = 0, simH = -1, rtcnV = 0, nightV = 0, tV = 0;
    std::string thS, rtcSt, winS, polS;
    int thD = 0, thL = 0, w1 = 0, w2 = 0;

    if (!parseKvInt(tok[1], "RAW=", rawV)) return false;
    if (!parseKvInt(tok[2], "LDR=", ldrV)) return false;
    if (!parseKvInt(tok[3], "SIMLDR=", simL)) return false;
    if (!parseKvInt(tok[4], "DARK=", darkV)) return false;
    if (!parseKvStr(tok[5], "TH=", thS) || !parsePair(thS, '/', thD, thL)) return false;
    if (!parseKvStr(tok[6], "RTC=", rtcSt)) return false;
    if (!parseKvInt(tok[9], "SIMH=", simH)) return false;
    if (!parseKvInt(tok[10], "RTCN=", rtcnV)) return false;
    if (!parseKvStr(tok[11], "WIN=", winS) || !parsePair(winS, '-', w1, w2)) return false;
    if (!parseKvStr(tok[12], "POL=", polS)) return false;
    if (!parseKvInt(tok[13], "NIGHT=", nightV)) return false;
    if (!parseKvInt(tok[14], "T=", tV)) return false;

    st.sleeping = false;
    st.rawLdr = static_cast<int>(rawV);
    st.ldrVal = static_cast<int>(ldrV);
    st.simLdr = static_cast<int>(simL);
    st.isDark = (darkV != 0);
    st.thDark = thD;
    st.thLight = thL;
    st.rtcStatus = rtcSt;
    st.rtcDate = tok[7];
    st.rtcStr = tok[8];
    st.simHour = static_cast<int>(simH);
    st.rtcNight = (rtcnV != 0);
    st.winStart = w1;
    st.winEnd = w2;
    st.policy = polS;
    st.isNight = (nightV != 0);
    st.tMs = tV;
    return true;
}

inline bool parseEvPhase(const std::string &line, NightState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 5 || tok[0] != "EV") return false;
    if (!parseBits3(tok[2])) return false;
    int64_t tV = 0;
    if (tok[3].rfind("STEP=", 0) != 0 || !parseKvInt(tok[4], "T=", tV)) return false;
    st.sleeping = false;
    st.phase = tok[1];
    st.bits = tok[2];
    st.tMs = tV;
    return true;
}

inline bool parseSleepEnter(const std::string &line, NightState &st) {
    auto tok = splitWs(trim(line));
    if (tok.size() != 6 || tok[0] != "EV" || tok[1] != "SLEEP_ENTER") return false;
    int64_t ldrV = 0, nightV = 0, tV = 0;
    if (!parseKvInt(tok[3], "LDR=", ldrV) || !parseKvInt(tok[4], "NIGHT=", nightV) || !parseKvInt(tok[5], "T=", tV))
        return false;
    st.sleeping = true;
    st.runState = "NIGHT_SLEEP";
    st.sleepType = tok[2];
    st.phase = "NIGHT_ON";
    st.bits = "010";
    st.ldrVal = static_cast<int>(ldrV);
    st.isNight = (nightV != 0);
    st.tMs = tV;
    return true;
}

} // namespace night
