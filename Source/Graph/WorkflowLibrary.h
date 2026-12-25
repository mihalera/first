// =============================================================================
//  WorkflowLibrary: searchable workflow templates, parameter locking, and
//  inter-instance ChainTransferCodec (Stage 6).
//
//  Header-only, zero JUCE dependency.
// =============================================================================
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace mibox
{
    struct ChainSnapshot
    {
        std::vector<std::string> moduleOrder;
        std::map<std::string, float> params;
    };

    class ParameterLockSet
    {
    public:
        void lock (const std::string& id) { locked.insert (id); }
        void unlock (const std::string& id) { locked.erase (id); }
        void toggle (const std::string& id)
        {
            if (isLocked (id))
                unlock (id);
            else
                lock (id);
        }
        bool isLocked (const std::string& id) const { return locked.find (id) != locked.end(); }
        void clear() { locked.clear(); }
        const std::set<std::string>& lockedIds() const noexcept { return locked; }

    private:
        std::set<std::string> locked;
    };

    struct WorkflowTemplate
    {
        std::string id;
        std::string name;
        std::string category;
        std::vector<std::string> tags;
        std::string description;
        std::vector<std::string> moduleOrder;
        std::map<std::string, float> defaultParams;
    };

    class WorkflowLibrary
    {
    public:
        WorkflowLibrary()
        {
            templates = {
                { "empty", "Empty Clean", "Utility",
                  { "clean", "bypass", "neutral", "utility" },
                  "Bit-exact empty starting chain with zero coloration.",
                  {}, {} },
                { "mixing", "Modern Mixing", "Mixing",
                  { "mix", "eq", "comp", "transient", "bus" },
                  "Balanced EQ, compressor, and transient starter chain.",
                  { "eq", "comp", "transient" },
                  { { "eq_hpf_hz", 30.0f }, { "comp_ratio", 2.5f } } },
                { "mastering", "Transparent Mastering", "Mastering",
                  { "master", "eq", "mb", "clipper", "limiter", "lufs" },
                  "Linear-friendly mastering chain with true-peak ceiling.",
                  { "eq", "mb_dyn", "stereo", "clipper", "limiter", "dither" },
                  { { "limiter_ceiling_db", -1.0f }, { "limiter_drive_db", 0.0f } } },
                { "vocal_lead", "Vocal Lead", "Vocal",
                  { "vocal", "pitch", "deesser", "comp", "space" },
                  "Manual-first lead vocal suite with ducking space.",
                  { "cleanup", "eq", "comp", "pitch", "vocal_space" },
                  { { "eq_hpf_hz", 85.0f }, { "deesser_amount", 0.3f }, { "comp_ratio", 3.0f } } },
                { "vocal_harmony", "Vocal Harmony Stack", "Vocal",
                  { "vocal", "harmony", "doubler", "dimension", "space" },
                  "Wide 4-voice harmony and shimmer doubler with mono-safe lows.",
                  { "eq", "vocal_voices", "vocal_dimension", "vocal_space" },
                  { { "eq_hpf_hz", 120.0f }, { "space_duck", 0.6f } } },
                { "podcast_cleanup", "Podcast Cleanup", "Restoration",
                  { "cleanup", "voice", "dehum", "denoise", "gate", "rider" },
                  "Streaming restoration chain for speech and broadcasts.",
                  { "dehum", "denoise", "cleanup", "rider", "limiter" },
                  { { "dehum_freq_hz", 50.0f }, { "denoise_reduction_db", 12.0f }, { "limiter_ceiling_db", -1.0f } } },
                { "drum_bus", "Drum Bus Punch", "Mixing",
                  { "drums", "bus", "comp", "transient", "clipper" },
                  "Glue compression, transient punch, and soft clipping.",
                  { "eq", "comp", "transient", "clipper" },
                  { { "comp_ratio", 4.0f }, { "clipper_drive_db", 2.0f } } },
                { "lofi_creative", "Lo-Fi Creative Color", "Creative",
                  { "creative", "tape", "vinyl", "lofi", "filter" },
                  "Optional vintage tape, vinyl surface, and modulation color.",
                  { "tape", "fx_bitcrusher", "vinyl", "space" },
                  { { "creative_intensity", 0.6f }, { "tape_drive", 0.45f } } }
            };
        }

        const std::vector<WorkflowTemplate>& all() const noexcept { return templates; }

        const WorkflowTemplate* findById (const std::string& id) const
        {
            for (const auto& t : templates)
                if (t.id == id)
                    return &t;
            return nullptr;
        }

        std::vector<WorkflowTemplate> search (const std::string& query,
                                              const std::string& categoryFilter = "") const
        {
            const std::string q = toLower (query);
            const std::string cat = toLower (categoryFilter);
            std::vector<WorkflowTemplate> out;
            for (const auto& t : templates)
            {
                if (! cat.empty() && toLower (t.category) != cat)
                    continue;
                if (q.empty())
                {
                    out.push_back (t);
                    continue;
                }
                bool hit = containsLower (t.id, q)
                        || containsLower (t.name, q)
                        || containsLower (t.category, q)
                        || containsLower (t.description, q);
                if (! hit)
                {
                    for (const auto& tag : t.tags)
                        if (containsLower (tag, q))
                        {
                            hit = true;
                            break;
                        }
                }
                if (hit)
                    out.push_back (t);
            }
            return out;
        }

    private:
        static std::string toLower (const std::string& s)
        {
            std::string out = s;
            for (char& ch : out)
                ch = static_cast<char> (std::tolower (static_cast<unsigned char> (ch)));
            return out;
        }

        static bool containsLower (const std::string& haystack, const std::string& needleLower)
        {
            return toLower (haystack).find (needleLower) != std::string::npos;
        }

        std::vector<WorkflowTemplate> templates;
    };

    /** Deterministic versioned inter-instance chain transfer serializer with
        FNV-1a 32-bit integrity checksum. */
    class ChainTransferCodec
    {
    public:
        static std::string serialize (const ChainSnapshot& snapshot)
        {
            std::ostringstream body;
            body << "MODULES=";
            for (std::size_t i = 0; i < snapshot.moduleOrder.size(); ++i)
            {
                if (i > 0)
                    body << ',';
                body << snapshot.moduleOrder[i];
            }
            body << '\n';

            body << std::setprecision (9);
            for (const auto& kv : snapshot.params)
                body << "PARAM " << kv.first << '=' << kv.second << '\n';

            const std::string bodyStr = body.str();
            const std::uint32_t hash = fnv1a (bodyStr);

            std::ostringstream full;
            full << "MIBOX_CHAIN_V1\n"
                 << "CRC=" << std::hex << std::setw (8) << std::setfill ('0') << hash << '\n'
                 << bodyStr;
            return full.str();
        }

        static bool deserialize (const std::string& payload, ChainSnapshot& outSnapshot)
        {
            const std::size_t nl1 = payload.find ('\n');
            if (nl1 == std::string::npos)
                return false;
            if (payload.substr (0, nl1) != "MIBOX_CHAIN_V1")
                return false;

            const std::size_t nl2 = payload.find ('\n', nl1 + 1);
            if (nl2 == std::string::npos)
                return false;
            const std::string crcLine = payload.substr (nl1 + 1, nl2 - nl1 - 1);
            if (crcLine.rfind ("CRC=", 0) != 0 || crcLine.size() != 12)
                return false;

            std::uint32_t expectedCrc = 0;
            try
            {
                expectedCrc = static_cast<std::uint32_t> (std::stoul (crcLine.substr (4), nullptr, 16));
            }
            catch (...)
            {
                return false;
            }

            const std::string body = payload.substr (nl2 + 1);
            if (fnv1a (body) != expectedCrc)
                return false;

            ChainSnapshot parsed;
            std::istringstream iss (body);
            std::string line;
            bool sawModules = false;
            while (std::getline (iss, line))
            {
                if (line.empty())
                    continue;
                if (line.rfind ("MODULES=", 0) == 0)
                {
                    sawModules = true;
                    const std::string list = line.substr (8);
                    if (! list.empty())
                    {
                        std::istringstream ms (list);
                        std::string item;
                        while (std::getline (ms, item, ','))
                            if (! item.empty())
                                parsed.moduleOrder.push_back (item);
                    }
                }
                else if (line.rfind ("PARAM ", 0) == 0)
                {
                    const std::size_t eq = line.find ('=');
                    if (eq == std::string::npos || eq <= 6)
                        return false;
                    const std::string key = line.substr (6, eq - 6);
                    float val = 0.0f;
                    try
                    {
                        val = std::stof (line.substr (eq + 1));
                    }
                    catch (...)
                    {
                        return false;
                    }
                    if (! std::isfinite (val))
                        return false;
                    parsed.params[key] = val;
                }
                else
                {
                    return false;
                }
            }

            if (! sawModules)
                return false;

            outSnapshot = std::move (parsed);
            return true;
        }

    private:
        static std::uint32_t fnv1a (const std::string& data) noexcept
        {
            std::uint32_t h = 2166136261u;
            for (char ch : data)
            {
                h ^= static_cast<std::uint32_t> (static_cast<unsigned char> (ch));
                h *= 16777619u;
            }
            return h;
        }
    };
} // namespace mibox
