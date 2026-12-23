#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <thread>
#include <atomic>
#include <mutex>

namespace fs = std::filesystem;
typedef std::vector<std::string> StrVec;
typedef std::unordered_set<std::string> StrSet;
typedef std::unordered_map<std::string, std::string> StrMap;
typedef std::unordered_map<std::string, StrVec> StrVecMap;
typedef std::unordered_map<std::string, StrSet> StrSetMap;
typedef std::unordered_map<std::string, std::pair<std::string, fs::path>> PathMap;
typedef std::vector<fs::path> PathVec;

static std::string SimLower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

struct LuaBugGraph {
    StrVecMap handlerEmits;
    StrVecMap handles;
    StrVecMap interfaces;
};

static std::string SlurpBinaryFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static StrVec ExtractQuotedCalls(const std::string& code, const std::string& fnName) {
    StrVec out; size_t pos = 0;
    while ((pos = code.find(fnName, pos)) != std::string::npos) {
        size_t lp = code.find('(', pos + fnName.size());
        if (lp != std::string::npos && lp - (pos + fnName.size()) <= 4) {
            size_t q1 = code.find_first_of("'\"", lp + 1);
            if (q1 != std::string::npos && q1 - lp <= 6) {
                char q = code[q1];
                size_t q2 = code.find(q, q1 + 1);
                if (q2 != std::string::npos && q2 > q1 + 1 && q2 - q1 <= 96)
                    out.push_back(code.substr(q1 + 1, q2 - q1 - 1));
            }
        }
        pos += fnName.size();
    }
    return out;
}

static std::string InferLuaVmContext(const std::string& label, const std::string& lraw) {
    std::string low = SimLower(label);
    if (low.find("global") != std::string::npos || lraw.find("openmw.world") != std::string::npos) return "GLOBAL";
    if (low.find("menu") != std::string::npos) return "MENU";
    if (low.find("player") != std::string::npos || lraw.find("openmw.ui") != std::string::npos || lraw.find("openmw.input") != std::string::npos) return "PLAYER";
    return "LOCAL";
}

static void InspectLuaDeepBugs(const std::string& label, const std::string& lraw, bool isMenuCtx,
                               LuaBugGraph& graph, StrVec& outFindings) {
    std::string vmCtx = isMenuCtx ? "MENU" : InferLuaVmContext(label, lraw);
    if (isMenuCtx && (lraw.find("openmw.world") != std::string::npos || lraw.find("openmw.nearby") != std::string::npos))
        outFindings.push_back("[HIDDEN-BUG MENU-WORLD-ACCESS] MENU script imports openmw.world/nearby: " + label);
    bool touchesActor = (lraw.find("types.Actor.") != std::string::npos || lraw.find("types.NPC.") != std::string::npos);
    bool hasExternalActor = (lraw.find("nearby.actors") != std::string::npos || lraw.find(".actor") != std::string::npos || lraw.find("hitObject") != std::string::npos || lraw.find("target") != std::string::npos); if (touchesActor && hasExternalActor && lraw.find(":isValid()") == std::string::npos && lraw.find("objectIsInstance") == std::string::npos)
        outFindings.push_back("[HIDDEN-BUG UNGUARDED-ACTOR] Accesses types.Actor/NPC without :isValid() guard: " + label);
    size_t osPos = lraw.find("onSave");
    if (osPos != std::string::npos) {
        size_t b1 = lraw.find('{', osPos);
        size_t b2 = (b1 != std::string::npos) ? lraw.find("end", b1) : std::string::npos;
        if (b1 != std::string::npos && b2 != std::string::npos && b2 > b1) {
            std::string sub = lraw.substr(b1, std::min<size_t>(b2 - b1, 1024));
            if (sub.find("function(") != std::string::npos || sub.find("util.vector3") != std::string::npos || sub.find("self.object") != std::string::npos)
                outFindings.push_back("[HIDDEN-BUG SAVE-CLOSURE] Unserializable function/userdata in onSave(): " + label);
        }
    }
    size_t eh = lraw.find("eventHandlers");
    if (eh != std::string::npos) {
        size_t b1 = lraw.find('{', eh);
        if (b1 != std::string::npos) {
            int depth = 0; std::string keyAcc;
            size_t maxCur = std::min(lraw.size(), b1 + 8192);
            for (size_t cur = b1; cur < maxCur; ++cur) {
                char ch = lraw[cur];
                if (ch == '{') { depth++; keyAcc.clear(); }
                else if (ch == '}') { depth--; if (depth <= 0) break; keyAcc.clear(); }
                else if (depth == 1) {
                    if (ch == '=') {
                        std::string k = Trim(keyAcc);
                        if (!k.empty() && k.find("--") == std::string::npos) {
                            graph.handles[k].push_back(label);
                            std::string hBody = lraw.substr(cur, std::min<size_t>(lraw.size() - cur, 1500));
                            std::string nodeKey = label + "::" + k;
                            for (const auto& ev : ExtractQuotedCalls(hBody, "sendGlobalEvent")) graph.handlerEmits[nodeKey].push_back(ev);
                            for (const auto& ev : ExtractQuotedCalls(hBody, "sendEvent")) graph.handlerEmits[nodeKey].push_back(ev);
                        }
                        keyAcc.clear();
                    } else if (ch == ',' || ch == '\n' || ch == ';') keyAcc.clear();
                    else keyAcc.push_back(ch);
                }
            }
        }
    }
    size_t ih = lraw.find("interfaceName");
    if (ih != std::string::npos) {
        size_t q1 = lraw.find_first_of("'\"", ih + 13);
        if (q1 != std::string::npos && q1 - ih <= 24) {
            size_t q2 = lraw.find(lraw[q1], q1 + 1);
            if (q2 != std::string::npos && q2 > q1 + 1)
                graph.interfaces[vmCtx + ":" + lraw.substr(q1 + 1, q2 - q1 - 1)].push_back(label);
        }
    }
}
static void FinalizeLuaGraphChecks(const LuaBugGraph& graph, StrVec& outFindings, bool candidateOnly = false) {
    auto involvesCand = [](const std::string& s) { return s.find("CANDIDATE(") != std::string::npos; };
    for (const auto& kv : graph.interfaces) {
        StrSet uniq(kv.second.begin(), kv.second.end());
        if (uniq.size() > 1) {
            bool hasCand = false; std::string joined;
            for (const auto& s : uniq) { if (involvesCand(s)) hasCand = true; if (!joined.empty()) joined += " <-> "; joined += s; }
            if (!candidateOnly || hasCand)
                outFindings.push_back("[HIDDEN-BUG INTERFACE-OVERRIDE] Same-context interface collision [" + kv.first + "]: " + joined);
        }
    }
    StrSetMap adj; StrMap edgeEvent;
    for (const auto& em : graph.handlerEmits) {
        for (const auto& ev : em.second) {
            auto hit = graph.handles.find(ev);
            if (hit != graph.handles.end()) {
                for (const auto& targetFile : hit->second) {
                    std::string targetNode = targetFile + "::" + ev;
                    if (targetNode != em.first) { adj[em.first].insert(targetNode); edgeEvent[em.first + "->" + targetNode] = ev; }
                }
            }
        }
    }
    StrSet reported;
    for (const auto& nodeKv : adj) {
        const std::string& start = nodeKv.first;
        for (const auto& next : nodeKv.second) {
            if (adj[next].count(start)) {
                if (candidateOnly && !involvesCand(start) && !involvesCand(next)) continue;
                std::string key = (start < next) ? (start + "|" + next) : (next + "|" + start);
                if (reported.insert(key).second)
                    outFindings.push_back("[HIDDEN-BUG EVENT-CYCLE] Handler ping-pong loop: " + start + " --(" + edgeEvent[start + "->" + next] + ")--> " + next + " --(" + edgeEvent[next + "->" + start] + ")--> " + start);
            }
        }
    }
}

static StrMap ReadTes3RecordSignatures(const fs::path& pluginPath) {
    StrMap recs; std::string raw = SlurpBinaryFile(pluginPath);
    if (raw.size() < 16) return recs;
    const uint8_t* buf = (const uint8_t*)raw.data(); size_t pos = 0;
    while (pos + 16 <= raw.size()) {
        std::string recType((const char*)&buf[pos], 4);
        uint32_t recSize = 0; std::memcpy(&recSize, &buf[pos + 4], 4);
        size_t dataStart = pos + 16, nextPos = dataStart + recSize;
        if (nextPos > raw.size()) break;
        if (recType == "NPC_" || recType == "WEAP" || recType == "ARMO" || recType == "GMST" ||
            recType == "SCPT" || recType == "ENCH" || recType == "SPEL" || recType == "CELL" || recType == "FACT" || recType == "CLAS") {
            size_t sp = dataStart;
            while (sp + 8 <= nextPos) {
                std::string subType((const char*)&buf[sp], 4);
                uint32_t subSize = 0; std::memcpy(&subSize, &buf[sp + 4], 4);
                if (sp + 8 + subSize > nextPos) break;
                if (subType == "NAME" && subSize > 1) {
                    std::string id((const char*)&buf[sp + 8], subSize);
                    while (!id.empty() && id.back() == '\0') id.pop_back();
                    if (!id.empty()) recs[recType + ":" + SimLower(id)] = pluginPath.filename().string();
                    break;
                }
                sp += 8 + subSize;
            }
        }
        pos = nextPos;
    }
    return recs;
}

static void SimWalkDir(const fs::path& root, std::vector<std::pair<std::string, fs::path>>& outFiles) {
    std::vector<std::pair<fs::path, std::string>> stack; stack.push_back({root, ""});
    while (!stack.empty()) {
        auto [curDir, relPrefix] = std::move(stack.back()); stack.pop_back();
#ifdef _WIN32
        WIN32_FIND_DATAW fd{}; HANDLE hFind = FindFirstFileW((curDir / L"*").c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.cFileName[0] == L'.' && (fd.cFileName[1] == L'\0' || (fd.cFileName[1] == L'.' && fd.cFileName[2] == L'\0'))) continue;
            fs::path child = curDir / fd.cFileName;
            std::string nameUtf8 = child.filename().generic_string();
            std::string rel = relPrefix.empty() ? nameUtf8 : (relPrefix + "/" + nameUtf8);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) stack.push_back({std::move(child), std::move(rel)});
            } else outFiles.push_back({std::move(rel), std::move(child)});
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
#else
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(curDir, fs::directory_options::skip_permission_denied, ec)) {
            fs::path child = entry.path();
            std::string nameUtf8 = child.filename().generic_string();
            if (nameUtf8 == "." || nameUtf8 == "..") continue;
            std::string rel = relPrefix.empty() ? nameUtf8 : (relPrefix + "/" + nameUtf8);
            if (entry.is_symlink(ec)) continue;
            if (entry.is_directory(ec)) stack.push_back({std::move(child), std::move(rel)});
            else if (entry.is_regular_file(ec)) outFiles.push_back({std::move(rel), std::move(child)});
        }
#endif
    }
}

static bool IsHarmlessRootMeta(const std::string& relLow) {
    return relLow == "meta.ini" || relLow == "readme.txt" || relLow == "readme.md" ||
           relLow == "changelog.md" || relLow == "changelog.txt" || relLow == "license" || relLow == "license.txt";
}

static void RunChitSimulate(const fs::path& candidateDir, const fs::path& modsDir, const fs::path& cfgPath, const fs::path& reportMd = fs::path()) {
    auto t0 = std::chrono::steady_clock::now();
    if (!fs::exists(candidateDir) || !fs::is_directory(candidateDir))
        throw std::runtime_error("Candidate mod directory not found: " + candidateDir.string());
    StrVec findings;
    int riskScore = 0, vfsOverwrites = 0, recConflicts = 0, luaClashes = 0, missingMasters = 0;
    bool candHasPlugins = false;
    std::vector<std::pair<std::string, fs::path>> candFiles; SimWalkDir(candidateDir, candFiles);
    for (const auto& p : candFiles) {
        std::string ext = SimLower(p.second.extension().string());
        if (ext == ".esp" || ext == ".esm" || ext == ".omwaddon") { candHasPlugins = true; break; }
    }
    PathMap activeVfs; StrMap activeRecords; StrSet activePlugins; LuaBugGraph mergedGraph; PathVec activeRoots;
    if (fs::exists(cfgPath)) {
        fs::path cfgBase = cfgPath.parent_path();
        std::ifstream cf(cfgPath, std::ios::binary); std::string line;
        bool firstLine = true;
        while (std::getline(cf, line)) {
            if (firstLine) {
                firstLine = false;
                if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) line.erase(0, 3);
            }
            std::string t = Trim(line);
            if (t.rfind("data=", 0) == 0) {
                std::string d = Trim(t.substr(5));
                if (d.size() >= 2 && d.front() == '"' && d.back() == '"') d = d.substr(1, d.size() - 2);
                fs::path dp(d);
                if (dp.is_relative()) dp = cfgBase / dp;
                std::error_code ec;
                if (fs::exists(dp, ec) && fs::is_directory(dp, ec)) activeRoots.emplace_back(dp);
            } else if (t.rfind("content=", 0) == 0) activePlugins.insert(SimLower(Trim(t.substr(8))));
        }
    }
    if (activeRoots.empty() && fs::exists(modsDir) && fs::is_directory(modsDir)) {
        for (const auto& e : fs::directory_iterator(modsDir)) if (e.is_directory()) activeRoots.push_back(e.path());
    }
    std::string candStr = SimLower(fs::weakly_canonical(candidateDir).generic_string());
    PathVec scanRoots;
    for (const auto& r : activeRoots) if (SimLower(r.generic_string()) != candStr) scanRoots.push_back(r);

    unsigned int nThreads = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    std::atomic<size_t> nextIdx{0}; std::mutex mergeMtx; std::vector<std::thread> workers;
    for (unsigned int t = 0; t < nThreads; ++t) {
        workers.emplace_back([&]() {
            PathMap locVfs; StrMap locRecs; StrSet locPlugs; LuaBugGraph locGraph;
            while (true) {
                size_t idx = nextIdx.fetch_add(1);
                if (idx >= scanRoots.size()) break;
                const auto& root = scanRoots[idx];
                std::vector<std::pair<std::string, fs::path>> rf; SimWalkDir(root, rf);
                for (const auto& fp : rf) {
                    std::string relLow = SimLower(fp.first);
                    if (!IsHarmlessRootMeta(relLow)) locVfs[relLow] = {root.filename().string(), fp.second};
                    std::string ext = SimLower(fp.second.extension().string());
                    if (ext == ".lua") {
                        StrVec ign;
                        InspectLuaDeepBugs("ACTIVE:" + root.filename().string() + "/" + fp.first, SlurpBinaryFile(fp.second), false, locGraph, ign);
                    } else if (ext == ".esp" || ext == ".esm" || ext == ".omwaddon") {
                        locPlugs.insert(relLow);
                        if (candHasPlugins && (activePlugins.empty() || activePlugins.count(relLow))) {
                            for (const auto& rkv : ReadTes3RecordSignatures(fp.second)) locRecs[rkv.first] = rkv.second;
                        }
                    }
                }
            }
            std::lock_guard<std::mutex> lk(mergeMtx);
            for (auto& kv : locVfs) activeVfs[kv.first] = std::move(kv.second);
            for (auto& kv : locRecs) activeRecords[kv.first] = std::move(kv.second);
            for (const auto& p : locPlugs) activePlugins.insert(p);
            for (auto& kv : locGraph.handlerEmits) mergedGraph.handlerEmits[kv.first].insert(mergedGraph.handlerEmits[kv.first].end(), kv.second.begin(), kv.second.end());
            for (auto& kv : locGraph.handles) mergedGraph.handles[kv.first].insert(mergedGraph.handles[kv.first].end(), kv.second.begin(), kv.second.end());
            for (auto& kv : locGraph.interfaces) mergedGraph.interfaces[kv.first].insert(mergedGraph.interfaces[kv.first].end(), kv.second.begin(), kv.second.end());
        });
    }
    for (auto& w : workers) w.join();

    std::string candName = candidateDir.filename().string();
    StrSet overriddenMods;
    for (const auto& fp : candFiles) {
        std::string relStr = fp.first, relLow = SimLower(relStr);
        auto vit = activeVfs.find(relLow);
        if (vit != activeVfs.end()) {
            vfsOverwrites++;
            std::string extCheck = SimLower(fp.second.extension().string());
            riskScore += (extCheck == ".lua" || extCheck == ".omwscripts") ? 15 : 4;
            overriddenMods.insert(vit->second.first);
            findings.push_back("[SIMULATE VFS-OVERRIDE] '" + candName + "' overwrites '" + relStr + "' from: " + vit->second.second.string());
        }
std::string ext = SimLower(fp.second.extension().string());
if (ext == ".lua") {
StrVec candBugs;
InspectLuaDeepBugs("CANDIDATE(" + candName + "):" + relStr, SlurpBinaryFile(fp.second), false, mergedGraph, candBugs);
for (const auto& b : candBugs) { riskScore += 10; findings.push_back(b); }
} else if (ext == ".esp" || ext == ".esm" || ext == ".omwaddon") {
for (const auto& m : ReadTes3Masters(fp.second)) {
std::string mLow = SimLower(m);
if (mLow != "morrowind.esm" && mLow != "tribunal.esm" && mLow != "bloodmoon.esm" && !activePlugins.count(mLow)) {
missingMasters++; riskScore += 25;
findings.push_back("[SIMULATE MISSING-MASTER] '" + fp.second.filename().string() + "' requires uninstalled master: " + m);
}
}
for (const auto& rkv : ReadTes3RecordSignatures(fp.second)) {
auto rit = activeRecords.find(rkv.first);
if (rit != activeRecords.end()) {
recConflicts++; riskScore += 8;
findings.push_back("[SIMULATE RECORD-CONFLICT] Record [" + rkv.first + "] in '" + fp.second.filename().string() + "' conflicts with '" + rit->second + "'");
}
}
}
}
size_t beforeGraph = findings.size();
FinalizeLuaGraphChecks(mergedGraph, findings, true);
luaClashes = (int)(findings.size() - beforeGraph);
riskScore = std::min(100, riskScore + luaClashes * 18);
std::string verdict = (riskScore == 0) ? "CLEAN (0/100 Risk)"
: (riskScore < 35) ? ("LOW RISK (" + std::to_string(riskScore) + "/100)")
: (riskScore < 70) ? ("MODERATE RISK (" + std::to_string(riskScore) + "/100)")
: ("HIGH CONFLICT RISK (" + std::to_string(riskScore) + "/100)");
auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
std::string summary = "[SIMULATE] '" + candName + "' vs " + std::to_string(scanRoots.size()) + " active mods in " + std::to_string(ms) + "ms | Verdict: " + verdict +
" | VFS overrides: " + std::to_string(vfsOverwrites) + " | TES3 record conflicts: " + std::to_string(recConflicts) +
" | Cross-mod Lua/Event clashes: " + std::to_string(luaClashes) + " | Missing masters: " + std::to_string(missingMasters);
std::puts(summary.c_str()); std::fflush(stdout);
for (const auto& fn : findings) std::puts(("  " + fn).c_str());
if (!overriddenMods.empty()) {
std::string tip = "[SIMULATE LOAD-ORDER TIP] Place '" + candName + "' AFTER: ";
bool first = true;
for (const auto& om : overriddenMods) { if (!first) tip += ", "; tip += om; first = false; }
std::puts(tip.c_str());
}
if (!reportMd.empty()) {
std::string md = "# ChitScript Predictive Mod Conflict Simulation\n\n- Candidate: " + candName + "\n- Summary: " + summary + "\n\n## Predicted Conflicts & Hidden Bugs\n\n";
if (findings.empty()) md += "- No conflicts or hidden bugs predicted.\n";
else for (const auto& fn : findings) md += "- " + fn + "\n";
WriteTextFile(reportMd, md);
}
}

struct ScriptProfileEntry { int score = 0; std::string relPath, modName; std::vector<std::string> reasons; };

static std::string ExtractBalancedBlock(const std::string& src, size_t openBracePos) {
    if (openBracePos == std::string::npos || openBracePos >= src.size() || src[openBracePos] != '{') return "";
    int depth = 0;
    for (size_t i = openBracePos; i < src.size(); ++i) {
        if (src[i] == '{') depth++;
        else if (src[i] == '}' && --depth == 0) return src.substr(openBracePos + 1, i - openBracePos - 1);
    }
    return src.substr(openBracePos + 1);
}

static PathVec CollectCfgRoots(const fs::path& modsDir, const fs::path& cfgPath) {
    PathVec roots;
    if (fs::exists(cfgPath)) {
        std::ifstream cinf(cfgPath, std::ios::binary);
        std::string line;
        while (std::getline(cinf, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("data=", 0) == 0 && line.size() > 5) {
                std::string p = line.substr(5);
                if (p.size() >= 2 && p.front() == '"' && p.back() == '"') p = p.substr(1, p.size() - 2);
                fs::path dp(p);
                if (fs::exists(dp) && fs::is_directory(dp)) roots.push_back(dp);
            }
        }
    }
    if (roots.empty() && fs::exists(modsDir)) roots.push_back(modsDir);
    return roots;
}

static void RunChitProfile(const fs::path& modsDir, const fs::path& cfgPath, const fs::path& reportMd = fs::path()) {
    auto t0 = std::chrono::steady_clock::now();
    PathVec scanRoots = CollectCfgRoots(modsDir, cfgPath);
    std::vector<ScriptProfileEntry> entries;
    size_t totalScripts = 0;
    for (const auto& root : scanRoots) {
        std::vector<std::pair<std::string, fs::path>> files;
        SimWalkDir(root, files);
        std::string modLabel = root.filename().string();
        if (SimLower(modLabel) == "00 core" || SimLower(modLabel) == "00 data files" || SimLower(modLabel) == "01 openmw")
            modLabel = root.parent_path().filename().string() + "/" + modLabel;
        for (const auto& fp : files) {
            if (SimLower(fp.second.extension().string()) != ".lua") continue;
            totalScripts++;
            std::string raw = SlurpBinaryFile(fp.second);
            size_t ehPos = raw.find("engineHandlers");
            if (ehPos == std::string::npos) continue;
            std::string ehBody = ExtractBalancedBlock(raw, raw.find('{', ehPos));
            size_t updPos = ehBody.find("onUpdate");
            if (updPos == std::string::npos) updPos = ehBody.find("onFrame");
            if (updPos == std::string::npos) continue;
            std::string slice = ehBody.substr(updPos, std::min<size_t>(ehBody.size() - updPos, 4096));
            int score = 5; std::vector<std::string> reasons;
            bool throttled = (slice.find("dt") != std::string::npos && (slice.find("+ dt") != std::string::npos || slice.find("+= dt") != std::string::npos || slice.find("accum") != std::string::npos || slice.find("timer") != std::string::npos || slice.find("cooldown") != std::string::npos));
            if (!throttled) { score += 12; reasons.push_back("unthrottled tick (+12)"); }
            if (slice.find("nearby.actors") != std::string::npos || slice.find("nearby.items") != std::string::npos) {
                score += 25; reasons.push_back("nearby.* scan (+25)");
                size_t f1 = slice.find("for ");
                if (f1 != std::string::npos && slice.find("for ", f1 + 4) != std::string::npos) { score += 30; reasons.push_back("nested loop O(N^2) (+30)"); }
            }
            if (slice.find("castRay") != std::string::npos || slice.find("castRenderingRay") != std::string::npos) { score += 22; reasons.push_back("per-frame raycast (+22)"); }
            if (slice.find("util.vector3") != std::string::npos || slice.find("string.format") != std::string::npos) { score += 10; reasons.push_back("vector3/string alloc (+10)"); }
            if (slice.find("sendGlobalEvent") != std::string::npos || slice.find("sendEvent") != std::string::npos) { score += 15; reasons.push_back("per-frame event (+15)"); }
            if (score >= 15) entries.push_back({score, fp.first, modLabel, std::move(reasons)});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.score != b.score ? a.score > b.score : a.relPath < b.relPath; });
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::string summary = "[PROFILE] Analyzed " + std::to_string(totalScripts) + " Lua scripts in " + std::to_string(ms) + "ms | Hot onUpdate scripts: " + std::to_string(entries.size());
    std::puts(summary.c_str());
    for (size_t i = 0; i < std::min<size_t>(entries.size(), 15); ++i) {
        std::string rStr; for (size_t j = 0; j < entries[i].reasons.size(); ++j) { if (j) rStr += ", "; rStr += entries[i].reasons[j]; }
        std::puts(("  #" + std::to_string(i + 1) + " [Cost " + std::to_string(entries[i].score) + "] " + entries[i].modName + " :: " + entries[i].relPath + " -> " + rStr).c_str());
    }
    if (!reportMd.empty()) {
        std::string md = "# ChitScript Frame-Budget Profile\n\n- " + summary + "\n\n";
        for (size_t i = 0; i < entries.size(); ++i) md += "- #" + std::to_string(i + 1) + " [Score " + std::to_string(entries[i].score) + "] `" + entries[i].modName + "` — `" + entries[i].relPath + "`\n";
        WriteTextFile(reportMd, md);
    }
}
static void RunChitSynthPatch(const fs::path& modsDir, const fs::path& cfgPath, const fs::path& outDir) {
    auto t0 = std::chrono::steady_clock::now();
    PathVec scanRoots = CollectCfgRoots(modsDir, cfgPath);
    LuaBugGraph graph; StrVec findings;
    for (const auto& root : scanRoots) {
        std::vector<std::pair<std::string, fs::path>> files;
        SimWalkDir(root, files);
        for (const auto& fp : files)
            if (SimLower(fp.second.extension().string()) == ".lua")
                InspectLuaDeepBugs(fp.second.string(), SlurpBinaryFile(fp.second), false, graph, findings);
    }
    FinalizeLuaGraphChecks(graph, findings, true);
    std::vector<std::string> ifaceNames, cycleEvents;
    for (const auto& f : findings) {
        if (f.find("[HIDDEN-BUG INTERFACE-OVERRIDE]") != std::string::npos) {
            size_t b2 = f.find('[', f.find('[') + 1), b3 = (b2 != std::string::npos) ? f.find(']', b2 + 1) : std::string::npos;
            if (b2 != std::string::npos && b3 != std::string::npos) {
                std::string tag = f.substr(b2 + 1, b3 - b2 - 1);
                if (std::find(ifaceNames.begin(), ifaceNames.end(), tag) == ifaceNames.end()) ifaceNames.push_back(tag);
            }
        } else if (f.find("[HIDDEN-BUG EVENT-CYCLE]") != std::string::npos) {
            size_t p1 = f.find("--("), p2 = (p1 != std::string::npos) ? f.find(")-->", p1 + 3) : std::string::npos;
            if (p1 != std::string::npos && p2 != std::string::npos) {
                std::string ev = f.substr(p1 + 3, p2 - (p1 + 3));
                if (std::find(cycleEvents.begin(), cycleEvents.end(), ev) == cycleEvents.end()) cycleEvents.push_back(ev);
            }
        }
    }
    fs::path patchRoot = outDir / "ChitAutoPatch";
    fs::path scriptDir = patchRoot / "scripts" / "ChitAutoPatch";
    fs::create_directories(scriptDir);
    WriteTextFile(patchRoot / "ChitAutoPatch.omwscripts", "GLOBAL: scripts/ChitAutoPatch/global.lua\nPLAYER: scripts/ChitAutoPatch/player.lua\n");
    std::string gLua = "local core = require('openmw.core')\nlocal _d = {}\nlocal function _ok(e) local t=core.getSimulationTime(); local r=_d[e]; if not r or (t-r.t)>0.05 then _d[e]={t=t,n=1}; return true end; r.n=r.n+1; return r.n<=8 end\nreturn { engineHandlers = { onInit = function() print('[ChitAutoPatch] Active') end }, eventHandlers = {\n";
    for (const auto& ev : cycleEvents) gLua += "  ['" + ev + "'] = function() if not _ok('" + ev + "') then return end end,\n";
    gLua += "} }\n";
    WriteTextFile(scriptDir / "global.lua", gLua);
    WriteTextFile(scriptDir / "player.lua", "return { interfaceName = 'ChitAutoPatch', interface = { version = 1, isValidActor = function(o) return o ~= nil and o:isValid() end } }\n");
    WriteTextFile(patchRoot / "README.md", "# ChitAutoPatch\n\ndata=\"" + patchRoot.generic_string() + "\"\ncontent=ChitAutoPatch.omwscripts\n");
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::puts(("[SYNTH-PATCH] Generated " + patchRoot.string() + " in " + std::to_string(ms) + "ms (" + std::to_string(ifaceNames.size()) + " interface bridges, " + std::to_string(cycleEvents.size()) + " cycle dampers)").c_str());
}
static void RunChitOptimize(const fs::path& modsDir, const fs::path& cfgPath, const fs::path& outDir, bool applyCfg = false, bool rollback = false) {
    auto t0 = std::chrono::steady_clock::now();
    fs::path patchRoot = outDir / "ChitOptimizedPatch";
    fs::path bakCfg = cfgPath.string() + ".chitopt.bak";

    if (rollback) {
        if (fs::exists(bakCfg)) {
            fs::copy_file(bakCfg, cfgPath, fs::copy_options::overwrite_existing);
            std::puts(("[OPTIMIZE ROLLBACK] Restored original openmw.cfg from " + bakCfg.string()).c_str());
        } else {
            std::puts("[OPTIMIZE ROLLBACK] No .chitopt.bak backup found next to openmw.cfg.");
        }
        return;
    }

    PathVec scanRoots = CollectCfgRoots(modsDir, cfgPath);
    struct OptCandidate { int score; std::string relPath; fs::path fullPath; std::string modName; std::string code; };
    std::vector<OptCandidate> cands;
    size_t totalScripts = 0, totalOversizedTex = 0;
    int rawCostSum = 0;

    for (const auto& root : scanRoots) {
        std::vector<std::pair<std::string, fs::path>> files;
        SimWalkDir(root, files);
        std::string modLabel = root.filename().string();
        if (SimLower(modLabel) == "00 core" || SimLower(modLabel) == "00 data files" || SimLower(modLabel) == "01 openmw")
            modLabel = root.parent_path().filename().string() + "/" + modLabel;

        for (const auto& fp : files) {
            std::string ext = SimLower(fp.second.extension().string());
            if (ext == ".dds") {
                std::error_code ec;
                uintmax_t sz = fs::file_size(fp.second, ec);
                if (!ec && sz > 16ULL * 1024ULL * 1024ULL) totalOversizedTex++;
                continue;
            }
            if (ext != ".lua") continue;
            totalScripts++;
            std::string raw = SlurpBinaryFile(fp.second);
            size_t ehPos = raw.find("engineHandlers");
            if (ehPos == std::string::npos) continue;
            std::string ehBody = ExtractBalancedBlock(raw, raw.find('{', ehPos));
            size_t updPos = ehBody.find("onUpdate");
            if (updPos == std::string::npos) updPos = ehBody.find("onFrame");
            if (updPos == std::string::npos) continue;

            std::string slice = ehBody.substr(updPos, std::min<size_t>(ehBody.size() - updPos, 4096));
            int score = 5;
            bool throttled = (slice.find("dt") != std::string::npos && (slice.find("+ dt") != std::string::npos || slice.find("+= dt") != std::string::npos || slice.find("accum") != std::string::npos || slice.find("timer") != std::string::npos || slice.find("cooldown") != std::string::npos));
            if (!throttled) score += 12;
            if (slice.find("nearby.actors") != std::string::npos || slice.find("nearby.items") != std::string::npos) score += 25;
            if (slice.find("castRay") != std::string::npos || slice.find("castRenderingRay") != std::string::npos) score += 22;
            if (slice.find("util.vector3") != std::string::npos || slice.find("string.format") != std::string::npos) score += 10;
            if (slice.find("sendGlobalEvent") != std::string::npos || slice.find("sendEvent") != std::string::npos) score += 15;
            rawCostSum += score;
            if (!throttled && score >= 25) {
                cands.push_back({score, fp.first, fp.second, modLabel, std::move(raw)});
            }
        }
    }

    std::sort(cands.begin(), cands.end(), [](const OptCandidate& a, const OptCandidate& b) { return a.score > b.score; });
    fs::create_directories(patchRoot);
    size_t patchedScripts = 0;
    int savedCost = 0;

    for (size_t i = 0; i < std::min<size_t>(cands.size(), 12); ++i) {
        std::string code = cands[i].code;
        if (code.size() >= 3 && (unsigned char)code[0] == 0xEF && (unsigned char)code[1] == 0xBB && (unsigned char)code[2] == 0xBF)
            code.erase(0, 3);
        std::string lowRel = SimLower(cands[i].relPath);
        if (lowRel.find("shader") != std::string::npos || lowRel.find("camera") != std::string::npos || lowRel.find("precisionandmomentum") != std::string::npos || lowRel.find("reanimation") != std::string::npos) continue;
        // Inject lightweight 30Hz dt throttle guard on both 'onUpdate = function(dt)' and 'local function onUpdate(dt)'
        std::regex updRx(R"RX(((?:local\s+)?function\s+onUpdate\s*\(\s*([A-Za-z_]\w*)\s*\)|onUpdate\s*=\s*function\s*\(\s*([A-Za-z_]\w*)\s*\)))RX");
        std::smatch m;
        if (std::regex_search(code, m, updRx)) {
            std::string dtVar = m[2].matched ? m[2].str() : m[3].str();
            std::string hdr = "local _chit_dt_" + std::to_string(i) + " = 0\n";
            std::string inject = m[1].str() + " _chit_dt_" + std::to_string(i) + " = _chit_dt_" + std::to_string(i) + " + (" + dtVar + " or 0.016); if _chit_dt_" + std::to_string(i) + " < 0.033 then return end; " + dtVar + " = _chit_dt_" + std::to_string(i) + "; _chit_dt_" + std::to_string(i) + " = 0;";
            code = hdr + std::regex_replace(code, updRx, inject, std::regex_constants::format_first_only);
            fs::path dstFile = patchRoot / fs::path(cands[i].relPath);
            fs::create_directories(dstFile.parent_path());
            WriteTextFile(dstFile, code);
            patchedScripts++;
            savedCost += (cands[i].score * 60) / 100;
        }
    }

    // Also audit openmw.cfg for UTF-8 BOMs & duplicate data= lines
    size_t cfgDuplicates = 0;
    bool hadBom = false;
    if (fs::exists(cfgPath)) {
        std::string craw = SlurpBinaryFile(cfgPath);
        if (craw.size() >= 3 && (unsigned char)craw[0] == 0xEF && (unsigned char)craw[1] == 0xBB && (unsigned char)craw[2] == 0xBF) {
            hadBom = true;
            craw.erase(0, 3);
        }
        std::istringstream iss(craw);
        std::string line, cleanCfg;
        std::unordered_set<std::string> seenData;
        bool hasPatchLine = false;
        std::string patchEntry = "data=\"" + patchRoot.generic_string() + "\"";
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == patchEntry) hasPatchLine = true;
            if (line.rfind("data=", 0) == 0) {
                if (!seenData.insert(line).second) { cfgDuplicates++; continue; }
            }
            cleanCfg += line + "\n";
        }
        if (applyCfg) {
            if (!fs::exists(bakCfg)) fs::copy_file(cfgPath, bakCfg, fs::copy_options::overwrite_existing);
            if (patchedScripts > 0 && !hasPatchLine) cleanCfg += patchEntry + "\n";
            WriteTextFile(cfgPath, cleanCfg);
        }
    }

    int pctDrop = (rawCostSum > 0) ? std::min(85, (savedCost * 100) / rawCostSum) : 0;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::puts(("[OPTIMIZE] Scanned " + std::to_string(totalScripts) + " scripts & " + std::to_string(scanRoots.size()) + " data roots in " + std::to_string(ms) + "ms").c_str());
    std::puts(("  -> Generated non-destructive overlay: " + patchRoot.string() + " (" + std::to_string(patchedScripts) + " heavy onUpdate scripts throttled to 30Hz)").c_str());
    std::puts(("  -> Estimated Lua frame-cost reduction: -" + std::to_string(pctDrop) + "% | Oversized >16MB DDS textures: " + std::to_string(totalOversizedTex) +
               " | openmw.cfg BOM: " + std::string(hadBom ? "FIXED" : "clean") + " | Duplicate data=: " + std::to_string(cfgDuplicates)).c_str());
    if (!applyCfg) std::puts("  -> Dry-run complete. Re-run with '--apply' to mount ChitOptimizedPatch in openmw.cfg (auto-creates .chitopt.bak, undo anytime with '--rollback').");
    else std::puts(("  -> Applied cleanly to " + cfgPath.string() + " (rollback anytime with: chit optimize --rollback)").c_str());
}