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
        std::ifstream cf(cfgPath, std::ios::binary); std::string line;
        while (std::getline(cf, line)) {
            std::string t = Trim(line);
            if (t.rfind("data=", 0) == 0) {
                std::string d = Trim(t.substr(5));
                if (d.size() >= 2 && d.front() == '"' && d.back() == '"') d = d.substr(1, d.size() - 2);
                if (fs::exists(d) && fs::is_directory(d)) activeRoots.emplace_back(d);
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
