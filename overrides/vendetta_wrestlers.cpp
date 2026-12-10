// Def Jam Vendetta (USA, SLUS-20639) — new wrestlers from mods (see vendetta_wrestlers.h for the folder).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The game keeps a wrestler in five tables, each with a fixed number of entries and other data straight after it. The
// game's code finds them through luis that config/patches.toml points at copies in the store's fixed area (each copy
// keeps the original's low 16 bits, so no offset changes): this file makes the copies at start-up and adds the mods'
// wrestlers after the game's. The move data is not copied: the boot's loader reads it straight into the store's place
// (its address goes through a patched lui too); the new records' entries are added once it is there.
//   the character table 0x27E100: 63 records of 0x20 {+0 full name, +4 short name, +8 height, +0xC weight (pointers to
//     text), +0x10 render, +0x14 grid icon, +0x18 the logo's index (< 60: the unlock index), +0x1C the model's DATA.BIN
//     entry}; read at 32 places in 13 functions;
//   Choose Fighter's grid 0x239EF0: 44 slots {base record, attires shown} in columns of two (top, bottom);
//   the size classes 0x234910 (a float per record) and the voice map 0x2599B8 (a voice row per record);
//   the move data 0x2331C8 (0x420 bytes): +0x70 + 16 x record = {?, WPAR, ?, WWAZ} for records 0-58.
// The grid's 44 is also built into Choose Fighter FUN_0014fbd8 (patched to read the size from 0x400 and the last scroll
// position, size - 22, from 0x404) and into its seven helpers, replaced here.
#include "vendetta_wrestlers.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_mods.h"
#include "vendetta_moves.h"
#include "vendetta_pictures.h"
#include "vendetta_store.h"
#include "vendetta_voicelines.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>

namespace vendetta_wrestlers
{
    namespace
    {
        using Fn = PS2Runtime::RecompiledFunction;

        constexpr uint32_t kGameCharacters = 0x27E100u, kGameGrid = 0x239EF0u;
        constexpr uint32_t kGameSizes = 0x234910u, kGameVoices = 0x2599B8u;
        constexpr uint32_t kGameVoiceTable = 0x25F938u, kVoiceRowSize = 0x34u, kGameVoiceRows = 44u, kVoiceRowRoom = 8192u;
        constexpr uint32_t kGameRecords = 63u;     // character records; 59-62 are the empty "Character A-D"
        constexpr uint32_t kMovesetRecords = 59u;  // records with moves in the move data
        constexpr uint32_t kGameSlots = 44u;
        constexpr uint32_t kRecordSize = 0x20u;
        constexpr uint32_t kPairs = 0x70u;         // the move data + 0x70 + 16 x record
        constexpr uint32_t kMovesetSize = 8u + 256u; // "WWAZ", its size, 128 u16 slots
        constexpr uint32_t kWparSize = 0xE0u;        // a fight record: 1,769 bits the game reads, 23 it never does
        constexpr uint32_t kGridSizeWord = 0x400u; // read by Choose Fighter (patched)
        constexpr uint32_t kLastScrollWord = 0x404u;
        constexpr uint32_t kWindow = 22u;          // the tiles Choose Fighter shows
        constexpr uint32_t kNoLogo = 12u;          // FUN_0017c2c0's "no logo"
        constexpr uint32_t kFirstLogoIndex = 60u;  // new attires' +0x18: past the logo table, answered by the logo hook

        // Choose Fighter's helpers (all read the grid; a0 = the front end, a1 = a slot or the scroll position)
        constexpr uint32_t kRecount = 0x151460u;   // FUN_00151460(counts): each slot's attires from the unlock counts
        constexpr uint32_t kCanUp = 0x151498u;     // the slot above (a bottom slot) can be picked
        constexpr uint32_t kCanDown = 0x151500u;   // the slot below (a top slot) can be picked
        constexpr uint32_t kLeft = 0x151568u;      // columns to the nearest pickable slot left in the row (0 = none)
        constexpr uint32_t kRight = 0x151620u;     // ... right
        constexpr uint32_t kAnyBefore = 0x1516E0u; // a pickable slot before this one (the left arrow)
        constexpr uint32_t kAnyAfter = 0x151770u;  // a pickable slot after the window starting here (the right arrow)
        constexpr uint32_t kLogo = 0x17C2C0u;      // FUN_0017c2c0(index): the name logo, 12 = none
        constexpr uint32_t kLoadMatch = 0x165838u, kMatchInit = 0x119D70u;
        // FUN_00184d78(context, group, n): every wrestler picture (group 3 a name logo n, 4 grid icon n / 2 with its
        // shade when n is odd, 6 a render n) is uploaded to one GS slot before each draw
        constexpr uint32_t kFindPicture = 0x184D78u;
        constexpr uint32_t kLogoSlot = 0x3E50u, kIconSlot = 0x3E80u, kRenderSlot = 0x3EC0u;
        // a new attire's pictures: numbers from here (its render and icon in its character record, its logo from the
        // logo lookup); the game is handed pictures it never shows to upload, drawn over by the mod's files
        constexpr uint32_t kPictureBase = 0x4000u;
        constexpr uint32_t kStandInRender = 59u, kStandInIcon = 59u, kStandInLogo = 0u;
        constexpr uint32_t kLogoByRecordCall = 0x146458u; // Survival's right panel asks FUN_0017c2c0 by record

        // The winner banner FUN_0016b818 draws each line with FUN_0016ba50: a text object (+0 / +4 the x / y scale,
        // +8 the width of a character the font lacks, +0xC the spacing after each character) measured by
        // FUN_001586c0(object, text) and drawn by FUN_001587a0(object, text, x, y) at x = its centre - width / 2,
        // y = its middle - 25 x the y scale. A line wider than kBannerWidth at the steady size is drawn smaller.
        constexpr uint32_t kTextMeasure = 0x1586C0u, kTextDraw = 0x1587A0u;
        constexpr uint32_t kBannerMeasured[] = {0x16BB8Cu, 0x16BCB0u, 0x16BDBCu}; // the returns from its measures
        constexpr uint32_t kBannerDrawn[] = {0x16BBCCu, 0x16BCE8u, 0x16BDFCu};    // ... and from its draws
        constexpr uint32_t kGlyphs = 0x23B3B8u; // the banner font: 16 bytes a glyph, +0 its left edge, +8 its right
        constexpr float kBannerWidth = 600.0f;  // of the screen's 640
        constexpr float kBannerHalfHeight = 25.0f;

        struct AttirePictures
        {
            uint32_t render = 0, icon = 0, shade = 0, logo = 0; // vendetta_pictures ids (0 = none)
            uint32_t gameRender = 0, gameIcon = 0;              // the "based on" attire's, when a file can't be shown
            int32_t gameLogo = -1;                              // a game wrestler's logo named in attire.json (-1 = none)
        };

        struct Wrestler
        {
            std::string modName;
            std::string name;                     // short
            std::vector<uint32_t> records;        // its attires
            std::vector<uint32_t> wpar;           // per attire: its fight values ("WPAR", size, 0xE0 bytes) in the store
            std::vector<uint32_t> wwaz;           // ... its moveset ("WWAZ", size, 128 u16 slots) in the store
            std::set<std::string> names;          // upper case: its folder's name, every attire's short and full name
            // one of the recomp's own (game\standard\): a file names it as it names a game wrestler. Per attire, as its
            // files made it, whatever a mod replaces later: its character record and its voice row
            bool own = false;
            std::vector<std::array<uint8_t, kRecordSize>> entries;
            std::vector<uint32_t> voices;
            uint32_t newSlot = 0; // a mod's (not the recomp's own): its number among the new slots asked for, from 1
        };

        uint8_t *g_rdram = nullptr;
        std::vector<Wrestler> g_wrestlers;
        std::vector<SlotFile> g_slotFiles;
        std::map<uint32_t, Movement> g_movement; // by record: the attires with a "movement" of their own
        std::vector<AttirePictures> g_attirePictures; // by record - 63
        std::vector<ModelFile> g_modelFiles;          // by record - 63 (an empty model: none of its own)
        constexpr const char *kModelNames[] = {"model.wrs", "model.glb", "model.gltf"};
        // the files that make an attire folder count (or its textures folder)
        constexpr const char *kAttireFiles[] = {"wrestler.json", "attire.json", "render.png", "icon.png", "logo.png",
                                                "model.wrs",     "model.glb",   "model.gltf"};
        constexpr size_t kMaxAttireFolders = 9; // looked at, to tell about the ones not used (3 at most for now)
        std::vector<std::pair<std::string, std::string>> g_gameNames; // the game's records' full and short names, upper
                                                                       // case, as the game has them (kept at start-up)

        // A game wrestler's attire replaced by a mod's (each attire is either replaced or the game's own; each part the
        // mod doesn't bring stays the game's)
        struct Replaced
        {
            std::string modName, gameName;
            std::set<std::string> names; // upper case: its own names (for moveset edits by name)
            uint32_t wpar = 0, wwaz = 0; // its own fight values / moveset in the store (0 = the game's)
            uint32_t pictures = ~0u;     // its pictures' index in g_attirePictures (~0u = none of its own)
            bool noLogo = false;         // a new identity (names or pictures) without a logo of its own: no logo
            uint32_t unlockIndex = 0;    // its +0x18: the logo and the story row go by it
            ModelFile model;             // empty: the game's model
            bool gameModel = false;      // a game wrestler's model named in attire.json (+0x1C written)
            size_t slotFile = SIZE_MAX;  // its moveset's entry in g_slotFiles
        };
        std::map<uint32_t, Replaced> g_replaced; // by record (base + attire; records 63+: an added attire)

        // A game wrestler whose Choose Fighter slot shows other than his own attires in their own places (attires he
        // doesn't have, or one of his own in another place): the slot points at new records (63+), one per place: a
        // copy of one of his own attires (replaced or not), or an added one; Story and Survival keep his own records
        struct Moved
        {
            uint32_t base = 0, gameCount = 0; // his own first record and attires
            uint32_t slot = 0;                // his grid slot
            uint32_t first = 0, count = 0;    // the new records
            std::vector<uint32_t> sources;    // per new record: the record whose move data it starts from
            std::vector<bool> pristine;       // ... as the game has it (a mod's attire is in that record's own place)
        };
        std::vector<Moved> g_moved;
        std::map<uint32_t, uint32_t> g_caps; // by a game wrestler's first record: the attires his slot shows at most
        uint32_t g_newEnd = kFirstNewRecord; // one past the new wrestlers' records (the moved slots' come after)
        constexpr uint32_t kUnlockTable = 0x27D610u; // 3 unlock flag indexes per base record: its attires (-1 = none)
        constexpr uint32_t kStoryRows = 0x27ED00u, kStoryRowSize = 0x38u, kStoryRowCount = 60u; // by unlock index
        constexpr uint32_t kHeroBuild = 0x13E958u; // FUN_0013e958(fighter): a story hero's build from his stats
        // FUN_00140bf0(out, profile, base): a signed-in profile's hero stats / 3, six ints at `out` (one block of 0x18 a
        // player from kHeroBonus), for a story hero's slot in Battle and Survival
        constexpr uint32_t kHeroUpgrades = 0x140BF0u, kHeroBonus = 0x2362A8u, kFrontEnd = 0x29E468u;
        constexpr uint32_t kIsArtist = 0x151808u; // FUN_00151808(record): records 37-48 = a locked tile's red silhouette
        constexpr const char *kStats[] = {"power", "speed", "grapple", "defense", "stamina", "charisma"};
        std::vector<uint32_t> g_firstAttires;         // each new wrestler's first attire (record - 63), in grid order
        constexpr int kWantBehind = 6, kWantAhead = 10; // wrestlers either side of a tile drawn whose pictures are read
        uint32_t g_endRecord = kFirstNewRecord;
        uint32_t g_voiceRows = kGameVoiceRows; // the voice table's rows in use (the mods' own voices after the game's 44)
        uint32_t g_slots = kGameSlots;            // Choose Fighter's slots (even)
        std::vector<uint32_t> g_newAttires;       // per slot from 44 as built (before any order): its attires (0 = the filler)
        // A project's own order ("fighter order"): each slot of Choose Fighter, the slot it was as built (0-43 the game's,
        // 44 on the recomp's own and the new ones in load order, then the filler); without one, each its own
        std::vector<uint32_t> g_slotOrigin;
        uint32_t g_newSlotsAsked = 0;             // the new slots asked for ("new slots", else the mods' "new" wrestlers)
        // "fighter starts": the four slots a player's cursor starts on (the first not taken by an earlier player, nor
        // locked); used only when the project has "fighter order" or "fighter starts" (else the game's own start)
        std::array<uint32_t, 4> g_startSlots = {6u, 7u, 8u, 9u};
        bool g_ownStarts = false;
        // FUN_0014fbd8's returns from the recount right after each of its four cursor starts (a computer player's, a person's)
        constexpr uint32_t kStartReturns[] = {0x1500ACu, 0x1500C8u, 0x150524u, 0x150540u, 0x150768u, 0x150784u, 0x1509F8u, 0x150A14u};
        constexpr uint32_t kPictureReturns[] = {0x14FDF0u, 0x14FE08u}; // ... and from its recount every picture
        // Whatever opens the screen puts the cursor on slot 7 (cursor 6, scroll 0) with no recount after it: a jal to one
        // of these hooks stands in for one of its stores (config/patches.toml), which the hook makes, noting the opening
        // for the screen's first picture
        constexpr uint32_t kHookOpenScroll = 0x1DF8A0u; // from User Setup FUN_00148120 0x1484B8 / 0x148830: sw $zero, 0x78($s2)
        constexpr uint32_t kHookOpenCursor = 0x1DF8A4u; // from FUN_0014da00 0x14DC00 / 0x14DC84: sw $a0, 0x74($s1)
        constexpr uint32_t kHookOpenTeams = 0x1DF8A8u;  // from the team set-up FUN_00146518 0x14684C: sw $a0, 0x74($s3)
        bool g_opened = false;
        bool g_moveDataReady = false;
        Fn g_originalLogo = nullptr, g_originalLoadMatch = nullptr, g_originalMatchInit = nullptr;
        Fn g_originalFindPicture = nullptr, g_originalHeroBuild = nullptr, g_originalHeroUpgrades = nullptr;
        Fn g_originalIsArtist = nullptr;
        Fn g_originalTextMeasure = nullptr, g_originalTextDraw = nullptr;
        float g_bannerShrink = 1.0f, g_bannerScaleY = 1.0f; // the line being drawn: its shrink and its y scale before it

        uint32_t read32(uint32_t address)
        {
            uint32_t value = 0;
            std::memcpy(&value, g_rdram + (address & PS2_RAM_MASK), 4);
            return value;
        }
        void write32(uint32_t address, uint32_t value) { std::memcpy(g_rdram + (address & PS2_RAM_MASK), &value, 4); }
        uint8_t *guest(uint32_t address) { return g_rdram + (address & PS2_RAM_MASK); }

        std::string upper(std::string text)
        {
            for (char &c : text)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return text;
        }

        std::string guestString(uint32_t address)
        {
            std::string text;
            if (address < 0x100000u || !vendetta_store::readable(address, 64u))
                return text;
            for (uint32_t i = 0; i < 64u && g_rdram[(address + i) & PS2_RAM_MASK]; ++i)
                text.push_back(static_cast<char>(g_rdram[(address + i) & PS2_RAM_MASK]));
            return text;
        }

        // Text the game's code reads (a name, a height): one copy each in the store's boot area.
        uint32_t guestText(const std::string &text)
        {
            const uint32_t address = vendetta_store::allocate(vendetta_store::Area::Boot,
                                                              static_cast<uint32_t>(text.size()) + 1u, "wrestler names", 4u);
            if (address)
                std::memcpy(guest(address), text.c_str(), text.size() + 1u);
            return address;
        }

        // One of the recomp's own wrestlers by its folder's name or any attire's names (upper case), or by one of its
        // records; null when it isn't one. They are read before any mod's, so they are there when a mod names one.
        const Wrestler *ownWrestler(const std::string &upperName)
        {
            for (const Wrestler &w : g_wrestlers)
                if (w.own && w.names.count(upperName))
                    return &w;
            return nullptr;
        }
        const Wrestler *ownWrestler(uint32_t record)
        {
            for (const Wrestler &w : g_wrestlers)
                if (w.own && record >= w.records.front() && record <= w.records.back())
                    return &w;
            return nullptr;
        }

        // A game wrestler by its full or short name (any case): its first record and how many attires it has (the
        // records after it with the same full name). One of the recomp's own wrestlers counts as one: its records (from
        // 63), read through gameEntry / gameValue / gameVoice / gameRecordName below.
        bool gameWrestler(const std::string &name, uint32_t &base, uint32_t &attires)
        {
            const std::string want = upper(name);
            for (uint32_t r = 0; r < kMovesetRecords; ++r)
            {
                const uint32_t entry = kGameCharacters + kRecordSize * r;
                if (upper(guestString(read32(entry))) != want && upper(guestString(read32(entry + 4u))) != want)
                    continue;
                const std::string full = guestString(read32(entry));
                base = r;
                attires = 1u;
                while (base + attires < kMovesetRecords &&
                       guestString(read32(kGameCharacters + kRecordSize * (base + attires))) == full)
                    ++attires;
                return true;
            }
            if (const Wrestler *own = ownWrestler(want))
            {
                base = own->records.front();
                attires = static_cast<uint32_t>(own->records.size());
                return true;
            }
            return false;
        }

        // A game record as the game has it (one of the recomp's own wrestlers': as its files made it): its 0x20 bytes,
        // its full name, the voice row it has
        const uint8_t *gameEntry(uint32_t record)
        {
            if (const Wrestler *own = ownWrestler(record))
                return own->entries[record - own->records.front()].data();
            return guest(kGameCharacters + kRecordSize * record);
        }
        std::string gameRecordName(uint32_t record)
        {
            uint32_t address = 0;
            std::memcpy(&address, gameEntry(record), 4);
            return guestString(address);
        }
        uint32_t gameVoice(uint32_t record)
        {
            if (const Wrestler *own = ownWrestler(record))
                return own->voices[record - own->records.front()];
            return read32(kGameVoices + 4u * record);
        }

        std::string text(const vendetta_mods::Json &j, const char *key, const std::string &otherwise = {})
        {
            const vendetta_mods::Json *v = j.find(key);
            return v && v->isString() ? v->text : otherwise;
        }

        bool readJson(const std::filesystem::path &file, vendetta_mods::Json &j, std::string &error)
        {
            std::vector<uint8_t> bytes;
            if (file.empty() || !vendetta_mods::readWhole(file, bytes))
            {
                error = "can't be read";
                return false;
            }
            if (!vendetta_mods::parseJson(std::string(bytes.begin(), bytes.end()), j, error))
                return false;
            if (!j.isObject())
                error = "should be { ... }";
            return j.isObject();
        }

        // The three files a wrestler folder once held: now parts of its wrestler.json. One found is named in mods.log
        // (once a folder) with where its contents go; "" when the folder has none.
        std::string oldFilesNote(const vendetta_mods::Mod &mod, const std::string &folder)
        {
            std::error_code ec;
            std::string note;
            int found = 0;
            for (const char *part : {"fight", "moveset"})
                if (std::filesystem::is_regular_file(mod.folder / (folder + "/" + part + ".json"), ec))
                {
                    note += (note.empty() ? "" : ", ") + std::string(part) + ".json (it goes in wrestler.json as \"" + part + "\")";
                    ++found;
                }
            return note.empty() ? note : note + (found > 1 ? " aren't" : " isn't") + " read any more";
        }

        // A wrestler's wrestler.json files, each read once: { "profile": { ... }, "fight": { ... }, "moveset": { ... } }.
        // An attire folder's file can hold any of the three: a part it leaves out comes from the wrestler folder's file.
        class WrestlerFiles
        {
        public:
            WrestlerFiles(const vendetta_mods::Mod &mod, std::string label) : m_mod(mod), m_label(std::move(label)) {}

            // The part `key` of the attire folder's wrestler.json, else the wrestler folder's (null: neither has it, or
            // the first file there can't be read: unreadable()). `where` = the file it came from (or was looked for in).
            const vendetta_mods::Json *part(const std::string &attireFolder, const std::string &folder, const char *key,
                                            std::string &where)
            {
                where = folder + "/wrestler.json";
                m_unreadable = false;
                for (const std::string &f : {attireFolder, folder})
                {
                    if (f.empty())
                        continue; // no attire folder (the wrestler folder is the attire)
                    const File &file = read(f);
                    if (!file.there)
                        continue;
                    where = f + "/wrestler.json";
                    if (!file.good)
                    {
                        m_unreadable = true;
                        return nullptr;
                    }
                    if (const vendetta_mods::Json *v = file.json.find(key))
                        return v;
                }
                return nullptr;
            }
            bool unreadable() const { return m_unreadable; } // the last part() stopped at a wrestler.json that can't be read

        private:
            struct File
            {
                bool there = false, good = false;
                vendetta_mods::Json json;
            };
            const File &read(const std::string &folder)
            {
                if (const auto it = m_files.find(folder); it != m_files.end())
                    return it->second;
                File &file = m_files[folder];
                const std::string where = folder + "/wrestler.json";
                if (const std::string note = oldFilesNote(m_mod, folder); !note.empty())
                    vendetta_mods::problem() << m_label << folder << ": " << note << std::endl;
                std::error_code ec;
                file.there = std::filesystem::is_regular_file(m_mod.folder / where, ec);
                if (!file.there)
                    return file;
                std::string error;
                file.good = readJson(vendetta_mods::modFile(m_mod, where, "wrestler"), file.json, error);
                if (!file.good)
                {
                    vendetta_mods::problem() << m_label << where << " can't be read: " << error << std::endl;
                    return file;
                }
                for (const auto &[key, value] : file.json.members)
                    if (key != "profile" && key != "fight" && key != "moveset" && key != "movement")
                        vendetta_mods::problem() << m_label << where << ": \"" << key << "\" isn't read"
                                                 << (key == "name" || key == "full name" || key == "height" || key == "weight" ||
                                                             key == "size" || key == "based on" || key == "sounds like" || key == "voice" ||
                                                             key == "story comment"
                                                         ? " here: it goes in \"profile\""
                                                         : " (wrestler.json holds \"profile\", \"fight\", \"moveset\" and \"movement\")")
                                                 << std::endl;
                if (const vendetta_mods::Json *profile = file.json.find("profile"); profile && profile->find("attires"))
                    vendetta_mods::problem() << m_label << where << ": \"attires\" isn't read: the attires are the folders attires\\1-3"
                                             << std::endl;
                return file;
            }
            const vendetta_mods::Mod &m_mod;
            std::string m_label;
            std::map<std::string, File> m_files;
            bool m_unreadable = false;
        };

        // The fight record, bit by bit, most significant first, in the order the game's FUN_0011ccb8 reads it.
        struct Bits
        {
            std::array<uint8_t, kWparSize> bytes{};
            uint32_t at = 0;
            void put(uint32_t value, uint32_t width)
            {
                for (uint32_t i = width; i-- > 0; ++at)
                    if ((value >> i) & 1u)
                        bytes[at >> 3] |= static_cast<uint8_t>(0x80u >> (at & 7u));
            }
        };

        bool isNumber(const vendetta_mods::Json *v) { return v && v->type == vendetta_mods::Json::Type::Number; }

        // wrestler.json's "movement": each row the game's style (a number), the game's set (a word) or a mod's set
        // (its name, of that row's type); problems named in `problems`
        void readMovement(const vendetta_mods::Json &j, Movement &out, std::vector<std::string> &problems)
        {
            for (const auto &[key, value] : j.members)
            {
                const auto row = std::find_if(movementRows().begin(), movementRows().end(),
                                              [&](const MovementRow &r) { return key == r.key; });
                if (row == movementRows().end())
                {
                    problems.push_back("\"" + key + "\" isn't one of the rows (\"stance\", \"walking\", \"run\", \"block\", "
                                       "\"dodge\", \"pin\", \"ring out: ...\", \"ring in: ...\")");
                    continue;
                }
                MovementPick pick;
                if (row->most >= 0 && isNumber(&value))
                {
                    if (value.number < 0 || value.number > row->most || value.number != std::floor(value.number))
                        problems.push_back("\"" + key + "\": the game's styles are 0-" + std::to_string(row->most) +
                                           ", or a movement set's name");
                    else
                        pick.style = static_cast<int>(value.number);
                }
                else if (value.isString() && std::any_of(row->words.begin(), row->words.end(),
                                                          [&](const char *w) { return value.text == w; }))
                    pick.word = value.text;
                else if (value.isString() && !value.text.empty())
                {
                    const std::string type = vendetta_moves::setType(value.text);
                    if (type.empty())
                        problems.push_back("\"" + key + "\": no mod has a movement set called \"" + value.text + "\"");
                    else if (type != key)
                        problems.push_back("\"" + key + "\": \"" + value.text + "\" is a " + type + " set, not a " + key + " one");
                    else
                        pick.set = value.text;
                }
                else
                {
                    std::string words;
                    for (const char *w : row->words)
                        words += (words.empty() ? "\"" : ", \"") + std::string(w) + "\"";
                    problems.push_back("\"" + key + "\": " +
                                       (row->most >= 0 ? "a style 0-" + std::to_string(row->most) : "one of " + words) +
                                       ", or a movement set's name");
                }
                out.rows[key] = pick;
            }
        }

        // The grunt sets (the 9 banks at 0x2610B4, 1-based in a voice row's +0x14) by the names a mod gives them, and by
        // their files' names; the special-move sounds (+0x1C, 0x26118C).
        constexpr const char *kGrunts[] = {"Asian Male", "Black Male 1", "Black Woman", "Deja", "Penny", "Carla",
                                           "Latino Male", "Black Male 2", "White Male"};
        constexpr const char *kGruntFiles[] = {"GRASIAN", "GRBBLACK", "GRBGIRL", "GRGIRL1", "GRGIRL2", "GRGIRL3",
                                               "GRLATINO", "GRSBLACK", "GRWHITE"};
        constexpr const char *kSpecialSounds[] = {"none", "kick", "punch", "cork", "chest", "boob", "ass"};

        // A wrestler's own voice: wrestler.json's "profile" "voice" { "intro line", "win line", "grunts", "gender",
        // "special-move sound", "shout type" } made a new row of the voice table (its copy in the store; 0x34 bytes: +0
        // its number, +4 / +8 Flex's and the crowd's bits (0: no line names him), +0xC the shout type 1-3, +0x10 1 man /
        // 0 woman, +0x14 the grunt set 1-9, +0x18 never read, +0x1C the special-move sound 0-6, +0x20 / +0x2A the intro /
        // win line's bank name, "*" = none). A line names a game wrestler (his line) or "none"; "special-move sound" is
        // none and "shout type" follows the gender (2 a man, 1 a woman) when left out. Returns the row, or -1 with the
        // problems named (the caller keeps another voice).
        int32_t voiceRow(const vendetta_mods::Json &voice, const std::string &label, const std::filesystem::path &folder)
        {
            if (!voice.isObject())
            {
                vendetta_mods::problem() << label << ": \"voice\" should be { ... }" << std::endl;
                return -1;
            }
            if (g_voiceRows >= kVoiceRowRoom)
            {
                vendetta_mods::problem() << label << ": no room for another voice" << std::endl;
                return -1;
            }
            std::array<uint8_t, kVoiceRowSize> row{};
            bool good = true;
            const auto put32 = [&row](uint32_t at, uint32_t value) { std::memcpy(row.data() + at, &value, 4); };
            const auto line = [&](const char *key, uint32_t at)
            {
                const std::string who = text(voice, key, "none");
                row[at] = '*';
                if (upper(who) == "NONE")
                    return;
                uint32_t first = 0, attires = 0;
                if (who.find('/') != std::string::npos || who.find('\\') != std::string::npos || who.find('.') != std::string::npos)
                {
                    // his own recording (a path from this wrestler.json's folder): a bank name of ours, played from PC
                    // memory (vendetta_voicelines.h); a file that can't be used leaves the line none, the problem named
                    const std::string name = vendetta_voicelines::add(g_voiceRows, at == 0x20u, folder / who, label);
                    if (!name.empty())
                    {
                        std::memset(row.data() + at, 0, 10u);
                        std::memcpy(row.data() + at, name.data(), std::min<size_t>(name.size(), 9u));
                    }
                }
                else if (gameWrestler(who, first, attires))
                {
                    const uint32_t his = ownWrestler(first) ? gameVoice(first) : read32(vendetta_store::kVoiceMap + 4u * first);
                    std::memcpy(row.data() + at, guest(vendetta_store::kVoiceTable + kVoiceRowSize * his + at), 10u);
                }
                else
                {
                    vendetta_mods::problem() << label << ": \"" << key << "\" names a game wrestler or \"none\" (\"" << who
                                             << "\" isn't one)" << std::endl;
                    good = false;
                }
            };
            line("intro line", 0x20u);
            line("win line", 0x2Au);
            const std::string gender = upper(text(voice, "gender"));
            if (gender != "MAN" && gender != "WOMAN")
            {
                vendetta_mods::problem() << label << ": \"voice\": \"gender\" is man or woman" << std::endl;
                good = false;
            }
            const bool man = gender == "MAN";
            const std::string grunts = upper(text(voice, "grunts"));
            uint32_t grunt = 0;
            for (uint32_t i = 0; i < 9u; ++i)
                if (grunts == upper(kGrunts[i]) || grunts == kGruntFiles[i])
                    grunt = i + 1u;
            if (grunt == 0u)
            {
                vendetta_mods::problem() << label << ": \"voice\": \"grunts\" is one of Asian Male, Black Male 1, Black Male 2, "
                                                    "Latino Male, White Male, Black Woman, Deja, Penny, Carla" << std::endl;
                good = false;
            }
            const std::string special = text(voice, "special-move sound", "none");
            uint32_t sound = ~0u;
            for (uint32_t i = 0; i < 7u; ++i)
                if (upper(special) == upper(kSpecialSounds[i]))
                    sound = i;
            if (sound == ~0u)
            {
                vendetta_mods::problem() << label << ": \"voice\": \"special-move sound\" is none, kick, punch, cork, chest, boob or ass"
                                         << " - none used" << std::endl;
                sound = 0u;
            }
            uint32_t shout = man ? 2u : 1u;
            if (const vendetta_mods::Json *s = voice.find("shout type"))
            {
                if (isNumber(s) && s->number >= 1 && s->number <= 3 && s->number == std::floor(s->number))
                    shout = static_cast<uint32_t>(s->number);
                else
                    vendetta_mods::problem() << label << ": \"voice\": \"shout type\" is 1, 2 or 3 - "
                                             << shout << " used (by the gender)" << std::endl;
            }
            if (!good)
                return -1;
            const uint32_t number = g_voiceRows++;
            put32(0x00u, number);
            put32(0x0Cu, shout);
            put32(0x10u, man ? 1u : 0u);
            put32(0x14u, grunt);
            put32(0x1Cu, sound);
            std::memcpy(guest(vendetta_store::kVoiceTable + kVoiceRowSize * number), row.data(), kVoiceRowSize);
            return static_cast<int32_t>(number);
        }

        // wrestler.json's "fight": every value of a wrestler's fight record (WPAR, unpacked by FUN_0011ccb8), each by name, none left
        // out. A missing or wrong value is named in `problems` (the wrestler is then left out).
        bool packFight(const vendetta_mods::Json &j, std::array<uint8_t, kWparSize> &out, std::vector<std::string> &problems)
        {
            Bits bits;
            const auto number = [&](const vendetta_mods::Json *group, const std::string &where, const char *key,
                                    uint32_t width, uint32_t scale = 1u) -> uint32_t
            {
                const vendetta_mods::Json *v = group ? group->find(key) : nullptr;
                const double most = static_cast<double>((1ull << width) - 1u) * scale;
                if (!isNumber(v) || v->number < 0 || v->number > most || v->number != std::floor(v->number) ||
                    static_cast<uint64_t>(v->number) % scale != 0u)
                {
                    problems.push_back(where + "\"" + key + "\": a whole number 0-" + std::to_string(static_cast<uint64_t>(most)) +
                                       (scale > 1u ? " in steps of " + std::to_string(scale) : ""));
                    return 0u;
                }
                return static_cast<uint32_t>(v->number) / scale;
            };
            const vendetta_mods::Json *styles = j.find("styles");
            bits.put(number(styles, "\"styles\": ", "stance", 4), 4);
            bits.put(number(styles, "\"styles\": ", "block and dodge", 3), 3);
            bits.put(number(styles, "\"styles\": ", "run", 2), 2);
            bits.put(number(styles, "\"styles\": ", "pin", 3), 3);
            bits.put(number(styles, "\"styles\": ", "reversal and parry", 2), 2);
            bits.put(number(styles, "\"styles\": ", "knockdown chance (never used)", 2), 2);
            bits.put(number(styles, "\"styles\": ", "dive reach", 3), 3);
            bits.put(number(styles, "\"styles\": ", "never read", 2), 2);
            bits.put(number(styles, "\"styles\": ", "grab reach", 2), 2);
            static const char *const kAreas[] = {"head", "body", "arms", "legs", "whole body"};
            for (const char *group : {"attack", "defence"})
                for (const char *area : kAreas)
                    bits.put(number(j.find(group), std::string("\"") + group + "\": ", area, 4), 4);
            const vendetta_mods::Json *stats = j.find("stats");
            for (const char *stat : {"power", "speed", "grapple", "defense", "stamina", "charisma"})
                bits.put(number(stats, "\"stats\": ", stat, 4), 4);
            const vendetta_mods::Json *computer = j.find("computer");
            const auto list = [&](const char *key, const std::vector<uint32_t> &widths)
            {
                const vendetta_mods::Json *a = computer ? computer->find(key) : nullptr;
                if (!a || !a->isArray() || a->items.size() != widths.size())
                {
                    problems.push_back(std::string("\"computer\": \"") + key + "\": a list of " + std::to_string(widths.size()) + " numbers");
                    for (uint32_t w : widths)
                        bits.put(0u, w);
                    return;
                }
                for (size_t k = 0; k < widths.size(); ++k)
                {
                    const double v = a->items[k].number;
                    const bool good = isNumber(&a->items[k]) && v >= 0 && v == std::floor(v) && v < static_cast<double>(1u << widths[k]);
                    if (!good)
                        problems.push_back(std::string("\"computer\": \"") + key + "\" item " + std::to_string(k + 1u) +
                                           ": a whole number 0-" + std::to_string((1u << widths[k]) - 1u));
                    bits.put(good ? static_cast<uint32_t>(v) : 0u, widths[k]);
                }
            };
            list("personality (the game replaces these)", {2, 2, 7, 3, 3, 7, 3, 2, 2, 3, 3, 2});
            list("skill in story", {7, 7, 7});
            list("skill in other modes", {7, 7, 7});
            const vendetta_mods::Json *flags = j.find("flags");
            static const char *const kFlags[] = {"man (never read)", "woman get-up animations", "state 94 other animation",
                                                 "ring in and out: athletic A", "ring in and out: heavy", "ring out: athletic B",
                                                 "ring out: athletic C", "ring in and out: woman", "fewer running grabs",
                                                 "story: KO never counts", "story: never taps out"};
            uint32_t flagBits = 0;
            for (uint32_t b = 0; b < 11u; ++b)
            {
                const vendetta_mods::Json *v = flags ? flags->find(kFlags[b]) : nullptr;
                if (!v || v->type != vendetta_mods::Json::Type::Bool)
                    problems.push_back(std::string("\"flags\": \"") + kFlags[b] + "\": true or false");
                else if (v->boolean)
                    flagBits |= 1u << b;
            }
            flagBits |= number(flags, "\"flags\": ", "bits 0x800-0x8000 (never read)", 5) << 11;
            bits.put(flagBits, 16);
            const vendetta_mods::Json *combos = j.find("combos");
            if (!combos || !combos->isArray() || combos->items.size() != 5u)
                problems.push_back("\"combos\": a list of 5 (an unused one: name \"\", steps [], points 0, momentum 0)");
            for (size_t c = 0; c < 5u; ++c)
            {
                const vendetta_mods::Json *combo = combos && combos->isArray() && c < combos->items.size() ? &combos->items[c] : nullptr;
                const std::string where = "\"combos\" " + std::to_string(c + 1u) + ": ";
                const vendetta_mods::Json *steps = combo ? combo->find("steps") : nullptr;
                if (!steps || !steps->isArray() || steps->items.size() > 5u)
                    problems.push_back(where + "\"steps\": a list of up to 5 (a slot 1-127, or a shared move 10000-10127)");
                for (size_t k = 0; k < 5u; ++k)
                {
                    uint32_t v = 0;
                    if (steps && steps->isArray() && k < steps->items.size())
                    {
                        const double n = steps->items[k].number;
                        if (isNumber(&steps->items[k]) && n >= 1 && n <= 127 && n == std::floor(n))
                            v = static_cast<uint32_t>(n);
                        else if (isNumber(&steps->items[k]) && n >= 10000 && n <= 10127 && n == std::floor(n))
                            v = static_cast<uint32_t>(n) - 10000u + 128u; // the game adds 0x2690 back (0x11D13C)
                        else
                            problems.push_back(where + "step " + std::to_string(k + 1u) + ": a slot 1-127 or a shared move 10000-10127");
                    }
                    bits.put(v, 8);
                }
                bits.put(number(combo, where, "points", 14, 10u), 14);
                bits.put(number(combo, where, "momentum", 7), 7);
                const vendetta_mods::Json *name = combo ? combo->find("name") : nullptr;
                std::string text = name && name->isString() ? name->text : std::string();
                if (!name || !name->isString() || text.size() > 31u)
                    problems.push_back(where + "\"name\": text of up to 31 letters");
                text.resize(32u, '\0');
                for (size_t k = 0; k < 32u; ++k)
                    bits.put(static_cast<uint8_t>(text[k]), 8);
            }
            bits.put(number(&j, "", "never read (the last 23 bits)", 23), 23);
            out = bits.bytes;
            return problems.empty();
        }

        // The number in "game move 56 CEMENT HANDS" (the name after it is for people), or -1.
        int gameMoveNumber(const std::string &value)
        {
            const std::string want = "GAME MOVE ";
            if (value.size() <= want.size() || upper(value.substr(0, want.size())) != want)
                return -1;
            char *end = nullptr;
            const long n = std::strtol(value.c_str() + want.size(), &end, 10);
            return end != value.c_str() + want.size() && n >= 0 && n < 999 ? static_cast<int>(n) : -1;
        }

        // wrestler.json's "moveset": all 128 slots, each "none", "game move <number> <name>", a mod's move by its name, or
        // { "move": ..., "flags": 0-15 } (bits 12-15 of the slot, which the game never reads). This gives the moveset
        // as far as it is known at start-up; a mod's move goes in at each match (vendetta_animations.cpp) and counts as
        // game move 0 until then.
        bool readMoveset(const vendetta_mods::Json &j, std::array<uint16_t, 128> &out, std::vector<std::string> &problems)
        {
            for (uint32_t slot = 0; slot < 128u; ++slot)
            {
                const vendetta_mods::Json *v = j.find(std::to_string(slot));
                const vendetta_mods::Json *move = v && v->isObject() ? v->find("move") : v;
                const vendetta_mods::Json *flags = v && v->isObject() ? v->find("flags") : nullptr;
                if (!move || !move->isString() || move->text.empty() ||
                    (flags && (!isNumber(flags) || flags->number < 0 || flags->number > 15)))
                {
                    problems.push_back("slot " + std::to_string(slot) +
                                       ": \"none\", \"game move <number>\", a mod's move by its name, or { \"move\": ..., \"flags\": 0-15 }");
                    out[slot] = 0u;
                    continue;
                }
                const uint32_t high = flags ? static_cast<uint32_t>(flags->number) << 12 : 0u;
                if (upper(move->text) == "NONE")
                    out[slot] = 0xFFFFu;
                else if (const int n = gameMoveNumber(move->text); n >= 0)
                    out[slot] = static_cast<uint16_t>(high | static_cast<uint32_t>(n));
                else if (upper(move->text.substr(0, 10)) == "GAME MOVE ")
                {
                    problems.push_back("slot " + std::to_string(slot) + ": \"" + move->text + "\": the game's moves are 0-998");
                    out[slot] = 0u;
                }
                else
                    out[slot] = static_cast<uint16_t>(high); // a mod's move: put in at each match
            }
            // the slots the game's code reads without asking FUN_00102ac8: empty = move 4095 or a division by zero
            for (uint32_t slot : {29u, 30u, 31u, 32u, 46u, 47u, 48u, 49u, 50u, 51u, 52u, 53u, 54u, 55u, 56u, 57u, 58u, 59u, 64u})
                if (out[slot] == 0xFFFFu)
                    problems.push_back("slot " + std::to_string(slot) + " can't be \"none\": the game always uses it");
            return problems.empty();
        }

        // The parts an attire takes from a game wrestler's attire instead of a file of its own: attire.json's
        // "model", "render", "icon", "logo", each { "game wrestler": "<full or short name>", "attire": n } (n from 1,
        // 1 when left out). Each part goes by the folders in order (the attire's, then the wrestler's): in each, the
        // part's own file wins, else attire.json's name; the first folder with either decides. The game keeps the four
        // as values of the named record (+0x10 render, +0x14 icon, +0x18 the unlock index the logo goes by, +0x1C the
        // model's DATA.BIN entry), so a part named is that value copied; nothing of the game goes into the mod.
        struct GamePicks
        {
            int32_t model = -1, render = -1, icon = -1, logo = -1; // the named game record, -1 = none named

            bool any() const { return model >= 0 || render >= 0 || icon >= 0 || logo >= 0; }
        };

        GamePicks readPicks(const vendetta_mods::Mod &mod, const std::string &attireFolder, const std::string &folder,
                            const std::string &label)
        {
            GamePicks picks;
            std::error_code ec;
            const std::array<std::pair<const char *, int32_t GamePicks::*>, 4> parts{
                {{"model", &GamePicks::model}, {"render", &GamePicks::render}, {"icon", &GamePicks::icon}, {"logo", &GamePicks::logo}}};
            std::array<bool, 4> decided{};
            for (const std::string &f : {attireFolder, folder})
            {
                if (f.empty())
                    continue;
                vendetta_mods::Json json;
                bool haveJson = false;
                if (std::filesystem::is_regular_file(mod.folder / (f + "/attire.json"), ec))
                {
                    std::string error;
                    haveJson = readJson(mod.folder / (f + "/attire.json"), json, error);
                    if (!haveJson)
                        vendetta_mods::problem() << label << ": " << f << "/attire.json " << error << " - not used" << std::endl;
                }
                for (size_t i = 0; i < parts.size(); ++i)
                {
                    if (decided[i])
                        continue;
                    const std::string part = parts[i].first;
                    bool file = false;
                    if (part == "model")
                    {
                        for (const char *modelName : kModelNames)
                            file = file || std::filesystem::is_regular_file(mod.folder / (f + "/" + modelName), ec);
                    }
                    else
                        file = std::filesystem::is_regular_file(mod.folder / (f + "/" + part + ".png"), ec);
                    const vendetta_mods::Json *named = haveJson ? json.find(part) : nullptr;
                    if (file)
                    {
                        decided[i] = true;
                        if (named)
                            vendetta_mods::problem() << label << ": " << f << " has its own " << part
                                                     << " and attire.json names a game wrestler's: its own is used" << std::endl;
                        continue;
                    }
                    if (!named)
                        continue;
                    decided[i] = true;
                    const vendetta_mods::Json *who = named->isObject() ? named->find("game wrestler") : nullptr;
                    const vendetta_mods::Json *which = named->isObject() ? named->find("attire") : nullptr;
                    uint32_t base = 0, count = 0;
                    if (!who || !who->isString() || (which && !isNumber(which)))
                    {
                        vendetta_mods::problem() << label << ": " << f << "/attire.json: \"" << part
                                                 << "\" should be { \"game wrestler\": \"<name>\", \"attire\": <number> } - not used" << std::endl;
                        continue;
                    }
                    if (!gameWrestler(who->text, base, count))
                    {
                        vendetta_mods::problem() << label << ": " << f << "/attire.json: \"" << part << "\": the game has no wrestler called \""
                                                 << who->text << "\" - not used" << std::endl;
                        continue;
                    }
                    const double n = which ? which->number : 1.0;
                    if (n < 1.0 || n > static_cast<double>(count) || n != static_cast<double>(static_cast<uint32_t>(n)))
                    {
                        vendetta_mods::problem() << label << ": " << f << "/attire.json: \"" << part << "\": " << who->text << " has "
                                                 << count << " attire" << (count == 1u ? "" : "s") << " in the game - not used" << std::endl;
                        continue;
                    }
                    picks.*(parts[i].second) = static_cast<int32_t>(base + static_cast<uint32_t>(n) - 1u);
                }
            }
            return picks;
        }

        // What a game record's part is: its render / icon number, its model's DATA.BIN entry, its logo (the logo
        // table's entry by its unlock index; 12 = none)
        constexpr uint32_t kLogoTable = 0x282580u, kLogoTableSize = 60u;
        uint32_t gameValue(int32_t record, uint32_t field)
        {
            uint32_t value = 0;
            std::memcpy(&value, gameEntry(static_cast<uint32_t>(record)) + field, 4);
            return value;
        }
        uint32_t gameLogo(int32_t record)
        {
            const uint32_t unlock = gameValue(record, 0x18u);
            return unlock < kLogoTableSize ? read32(kLogoTable + 4u * unlock) : kNoLogo;
        }
        std::string pickText(int32_t record)
        {
            uint32_t base = 0, count = 0;
            const std::string name = gameRecordName(static_cast<uint32_t>(record));
            gameWrestler(name, base, count);
            return count > 1u ? name + "'s attire " + std::to_string(static_cast<uint32_t>(record) - base + 1u) : name + "'s";
        }

        // A picture number as the game can show it itself: one of ours (from kPictureBase: an attire's own pictures)
        // gives the game picture kept for when its file can't be shown
        uint32_t gameRenderOf(uint32_t number)
        {
            for (int i = 0; i < 4 && number >= kPictureBase && number - kPictureBase < g_attirePictures.size(); ++i)
                number = g_attirePictures[number - kPictureBase].gameRender;
            return number;
        }
        uint32_t gameIconOf(uint32_t number)
        {
            for (int i = 0; i < 4 && number >= kPictureBase && number - kPictureBase < g_attirePictures.size(); ++i)
                number = g_attirePictures[number - kPictureBase].gameIcon;
            return number;
        }

        // A grid icon's shade (the black and white copy a picked wrestler's tile shows): shade.png beside the icon when
        // the folder has one, as it is (black, its alpha how dark); else made from the icon
        uint32_t addShade(const std::filesystem::path &icon)
        {
            std::error_code ec;
            const std::filesystem::path own = icon.parent_path() / "shade.png";
            return std::filesystem::is_regular_file(own, ec)
                       ? vendetta_pictures::add(own, 64u, 64u, 4u)
                       : vendetta_pictures::add(icon, 64u, 64u, 4u, vendetta_pictures::Kind::Shadow);
        }

        // An own wrestler's attire as a file names it "from the game": its model file (null: none)
        const ModelFile *ownModel(int32_t record)
        {
            const uint32_t r = static_cast<uint32_t>(record);
            return record >= 0 && ownWrestler(r) && r - kFirstNewRecord < g_modelFiles.size() && !g_modelFiles[r - kFirstNewRecord].model.empty()
                       ? &g_modelFiles[r - kFirstNewRecord]
                       : nullptr;
        }

        // The mods' wrestlers: their records, character records, sizes and voices (the tables already copied).
        // One attire of a wrestler a mod brings: the wrestler's folder in the mod, and the attire's own folder under it
        // ("" = the wrestler folder itself is the attire)
        struct Source
        {
            const vendetta_mods::Mod *mod = nullptr;
            std::string folder, attireFolder;
        };
        // One place of a Choose Fighter slot: a mod's attire, or (own = 1 to 3, a game wrestler's slot only) one of his own
        struct Place
        {
            Source source;
            uint32_t own = 0;
        };
        // The project's own list of who is on Choose Fighter. project.json:
        //   "roster": { "<game wrestler>": [ <place>, ... ], ... }    his slot, place by place (1 to 3)
        //   "new slots": [ [ <place>, ... ], ... ]                    slots after the game's and the recomp's own
        //   <place> = { "mod": "<a mod's id>", "wrestler": "<its folder in that mod>", "attire": <n> }   that attire
        //           | { "game": <n> }                                 the game wrestler's own attire n (his slot only)
        // A game wrestler it doesn't name keeps his own attires. With either key the mods' own "replace" / "new"
        // wrestlers say nothing: they are only where a mod was made to go.
        struct Roster
        {
            std::vector<std::pair<std::string, std::vector<Place>>> slots;
            std::vector<std::vector<Place>> newSlots;
            std::vector<uint32_t> newSlotNumbers; // each one's number in "new slots" (from 1)
            uint32_t newSlotsAsked = 0;
        };

        const Roster *projectRoster()
        {
            static std::unique_ptr<Roster> roster;
            static bool read = false;
            if (read)
                return roster.get();
            read = true;
            const vendetta_mods::Project *const project = vendetta_mods::currentProject();
            const vendetta_mods::Json *const slots = project ? project->manifest.find("roster") : nullptr;
            const vendetta_mods::Json *const fresh = project ? project->manifest.find("new slots") : nullptr;
            if (!slots && !fresh)
                return nullptr;
            roster = std::make_unique<Roster>();
            // one slot's places; a place that can't be read stops the project (the slot would not be what was chosen)
            const auto places = [&](const vendetta_mods::Json &list, const std::string &slotName, bool gameSlot, std::vector<Place> &out)
            {
                const std::string label = "[wrestlers] " + project->name + ": " + slotName;
                const auto bad = [&](const std::string &why, const std::string &forPlayer)
                {
                    vendetta_mods::problem() << label << ": " << why << std::endl;
                    vendetta_mods::blocking(project->name + ": " + forPlayer);
                };
                if (!list.isArray() || list.items.empty())
                {
                    bad("should be a list of 1 to 3 attires", slotName + " has no attires.");
                    return;
                }
                for (const vendetta_mods::Json &item : list.items)
                {
                    if (out.size() == 3u)
                    {
                        vendetta_mods::problem() << label << ": 3 attires is the most; the rest is left out" << std::endl;
                        break;
                    }
                    Place place;
                    const vendetta_mods::Json *const own = item.isObject() ? item.find("game") : nullptr;
                    if (own)
                    {
                        if (!gameSlot || !isNumber(own) || own->number < 1.0 || own->number > 3.0)
                        {
                            bad("\"game\" is one of the game wrestler's own attires, 1 to 3, in his own slot",
                                slotName + " names an attire the game doesn't have.");
                            continue;
                        }
                        place.own = static_cast<uint32_t>(own->number);
                        out.push_back(place);
                        continue;
                    }
                    const std::string id = item.isObject() ? text(item, "mod") : std::string();
                    const std::string folder = item.isObject() ? text(item, "wrestler") : std::string();
                    const vendetta_mods::Json *const number = item.isObject() ? item.find("attire") : nullptr;
                    const uint32_t attire = isNumber(number) && number->number >= 1.0 ? static_cast<uint32_t>(number->number) : 1u;
                    const vendetta_mods::Mod *const mod = vendetta_mods::modWithId(id);
                    if (!mod)
                    {
                        bad("the mod \"" + id + "\" isn't on in this project",
                            slotName + " uses " + vendetta_mods::nameOfId(id) + ", which is off or isn't in the project.");
                        continue;
                    }
                    std::error_code ec;
                    const std::string attireFolder = folder + "/attires/" + std::to_string(attire);
                    if (folder.empty() || folder.find("..") != std::string::npos || !std::filesystem::is_directory(mod->folder / folder, ec))
                        bad(mod->name + " has no wrestler folder \"" + folder + "\"", slotName + " uses a wrestler " + mod->name + " doesn't have.");
                    else if (std::filesystem::is_directory(mod->folder / attireFolder, ec))
                        place.source = {mod, folder, attireFolder};
                    else if (attire == 1u && !std::filesystem::is_directory(mod->folder / (folder + "/attires"), ec))
                        place.source = {mod, folder, std::string()};
                    else
                        bad(mod->name + ": " + folder + " has no attire " + std::to_string(attire),
                            slotName + " uses an attire " + mod->name + " doesn't have.");
                    if (place.source.mod)
                        out.push_back(place);
                }
            };
            if (slots && slots->isObject())
                for (const auto &[gameName, list] : slots->members)
                {
                    std::vector<Place> out;
                    places(list, gameName + (!gameName.empty() && (gameName.back() == 's' || gameName.back() == 'S') ? "' slot" : "'s slot"), true, out);
                    if (!out.empty())
                        roster->slots.emplace_back(gameName, std::move(out));
                }
            else if (slots)
                vendetta_mods::problem() << "[wrestlers] " << project->name << ": \"roster\" should be { \"<game wrestler>\": [ ... ] }" << std::endl;
            if (fresh && fresh->isArray())
                roster->newSlotsAsked = static_cast<uint32_t>(fresh->items.size());
            if (fresh && fresh->isArray())
                for (size_t i = 0; i < fresh->items.size(); ++i)
                {
                    std::vector<Place> out;
                    places(fresh->items[i], "new slot " + std::to_string(i + 1u), false, out);
                    if (!out.empty())
                    {
                        roster->newSlots.push_back(std::move(out));
                        roster->newSlotNumbers.push_back(static_cast<uint32_t>(i + 1u));
                    }
                }
            else if (fresh)
                vendetta_mods::problem() << "[wrestlers] " << project->name << ": \"new slots\" should be a list of slots" << std::endl;
            std::cerr << "[wrestlers] " << project->name << "'s own list: " << roster->slots.size() << " of the game's slots changed, "
                      << roster->newSlots.size() << " new" << std::endl;
            return roster.get();
        }

        // A new wrestler: one Choose Fighter slot after the game's, its attires in this order. Each attire is a mod's
        // (its wrestler folder there, and the attire's own folder under it); they can be different mods'.
        void addWrestler(const std::vector<Source> &sources)
        {
            const size_t attires = sources.size();
            std::error_code ec;
            const vendetta_mods::Mod &mod = *sources.front().mod; // (the first attire's, where no one attire is meant)

            // each attire's "profile": its own folder's wrestler.json's, whole, else the wrestler folder's
            struct Info
            {
                std::string name, full, height, weight;
                float size = 1.0f;
                uint32_t looksBase = 0, looksCount = 0, voiceBase = 0, voiceCount = 0;
                int32_t voiceRow = -1; // his own voice's row ("voice"), else a game wrestler's ("sounds like")
                bool ownModel = false;
                GamePicks picks; // the parts named from game wrestlers (attire.json)
            };
            std::vector<Info> infos(attires);
            std::map<const vendetta_mods::Mod *, std::unique_ptr<WrestlerFiles>> fileSets; // each mod's files, read once
            const auto filesOf = [&](const vendetta_mods::Mod &m) -> WrestlerFiles &
            {
                std::unique_ptr<WrestlerFiles> &set = fileSets[&m];
                if (!set)
                    set = std::make_unique<WrestlerFiles>(m, "[wrestlers] " + m.name + ": ");
                return *set;
            };
            const auto modelIn = [&](const vendetta_mods::Mod &mod, const std::string &folder)
            {
                for (const char *modelName : kModelNames)
                    if (std::filesystem::is_regular_file(mod.folder / (folder + "/" + modelName), ec))
                        return true;
                return false;
            };
            bool anyModel = false;
            for (const Source &source : sources)
                anyModel = anyModel || modelIn(*source.mod, source.folder) ||
                           (!source.attireFolder.empty() && modelIn(*source.mod, source.attireFolder));
            bool good = true;
            std::set<std::string> told; // a file's notes once
            std::map<const vendetta_mods::Json *, int32_t> voiceRows; // the voices made, by "voice" block
            for (size_t k = 0; k < attires && good; ++k)
            {
                const vendetta_mods::Mod &mod = *sources[k].mod; // this attire's own mod and folders
                const std::string &folderK = sources[k].folder, &attireK = sources[k].attireFolder;
                WrestlerFiles &files = filesOf(mod);
                std::string where;
                const vendetta_mods::Json *profile = files.part(attireK, folderK, "profile", where);
                if (!profile || !profile->isObject())
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << where
                                             << (files.unreadable() ? " can't be read"
                                                 : !profile         ? ": no \"profile\""
                                                                    : ": \"profile\" should be { ... }")
                                             << " - left out" << std::endl;
                    good = false;
                    break;
                }
                const vendetta_mods::Json &j = *profile;
                Info &info = infos[k];
                info.name = text(j, "name");
                info.full = text(j, "full name", info.name);
                info.height = text(j, "height");
                info.weight = text(j, "weight");
                if (info.name.empty())
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << where << ": no \"name\" - left out" << std::endl;
                    good = false;
                    break;
                }
                // a model of its own (the attire's folder, else the wrestler's): Briggs' model stands behind
                // it, whatever "based on" says (only for the game's own work: its bones posed, its shadow; and
                // the pictures when the mod brings none, and the whole model if the mod's can't be used); a
                // model whose rig is another game model's (Capone's) gets that model behind it instead, picked
                // at start by vendetta_wrestlerdraw.cpp. An attire without one, beside attires with one, also
                // gets Briggs'.
                // a game wrestler's model named in attire.json: its record is the one this attire looks like
                info.picks = readPicks(mod, attireK, folderK, "[wrestlers] " + mod.name + ": " + info.name);
                info.ownModel = info.picks.model < 0 && (modelIn(mod, folderK) || (!attireK.empty() && modelIn(mod, attireK)));
                const std::string named = text(j, "based on", "");
                const std::string basedOn =
                    info.picks.model >= 0 && named.empty() ? gameRecordName(static_cast<uint32_t>(info.picks.model))
                    : info.ownModel || (anyModel && named.empty() && info.picks.model < 0) ? std::string("Briggs")
                                                                                            : named;
                if (info.ownModel && !named.empty() && upper(named) != "BRIGGS" && told.insert(where + "#based").second)
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name << ": \"based on\": \"" << named
                                             << "\" isn't used: with a model of its own, Briggs' model (or the game model with its rig) stands behind it"
                                             << std::endl;
                if (!gameWrestler(basedOn, info.looksBase, info.looksCount))
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name
                                             << ": \"based on\" must name a game wrestler (\"" << basedOn << "\" isn't one) - left out"
                                             << std::endl;
                    good = false;
                    break;
                }
                const std::string soundsLike = text(j, "sounds like", basedOn);
                if (const vendetta_mods::Json *voice = j.find("voice"))
                {
                    // one row per "voice" block (the attires sharing a profile share the row)
                    if (const auto made = voiceRows.find(voice); made != voiceRows.end())
                        info.voiceRow = made->second;
                    else
                        voiceRows[voice] = info.voiceRow = voiceRow(*voice, "[wrestlers] " + mod.name + ": " + info.name,
                                                                    (mod.folder / where).parent_path());
                    if (info.voiceRow < 0)
                    {
                        vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name
                                                 << ": his \"voice\" can't be made - left out" << std::endl;
                        good = false;
                        break;
                    }
                }
                else if (!gameWrestler(soundsLike, info.voiceBase, info.voiceCount))
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name
                                             << ": \"sounds like\" must name a game wrestler (\"" << soundsLike << "\" isn't one) - left out"
                                             << std::endl;
                    good = false;
                    break;
                }
                const std::string sizeText = upper(text(j, "size", "normal"));
                if (sizeText == "SHORT")
                    info.size = 0.95f;
                else if (sizeText == "TALL")
                    info.size = 1.05f;
                else if (sizeText != "NORMAL" && told.insert(where + "#size").second)
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name
                                             << ": \"size\" is short, normal or tall - normal used" << std::endl;
            }
            if (!good)
                return;
            const std::string name = infos[0].name, full = infos[0].full;

            // each attire's fight values and moveset: its own folder's wrestler.json's "fight" / "moveset", else
            // the wrestler folder's
            std::vector<std::array<uint8_t, kWparSize>> fights(attires);
            std::vector<std::array<uint16_t, 128>> movesets(attires);
            std::vector<std::filesystem::path> movesetFiles(attires);
            std::set<std::string> toldParts; // a part shared by the attires: its problems once
            for (size_t k = 0; k < attires; ++k)
                for (const std::string key : {"fight", "moveset"})
                {
                    const vendetta_mods::Mod &mod = *sources[k].mod; // this attire's own mod and folders
                    const std::string &folderK = sources[k].folder, &attireK = sources[k].attireFolder;
                    WrestlerFiles &files = filesOf(mod);
                    std::string where;
                    const vendetta_mods::Json *data = files.part(attireK, folderK, key.c_str(), where);
                    std::vector<std::string> problems;
                    if (!data)
                        problems.push_back(files.unreadable() ? "can't be read" : "no \"" + key + "\"");
                    else if (!data->isObject())
                        problems.push_back("\"" + key + "\" should be { ... }");
                    else if (key == "fight")
                        packFight(*data, fights[k], problems);
                    else
                    {
                        readMoveset(*data, movesets[k], problems);
                        movesetFiles[k] = vendetta_mods::modFile(mod, where, "wrestler");
                    }
                    if (toldParts.insert(where + "#" + key).second)
                        for (const std::string &problem : problems)
                            std::cerr << "[wrestlers] " << mod.name << ": " << infos[k].name << ": " << where << ": "
                                      << (data ? "\"" + key + "\": " : std::string()) << problem << std::endl;
                    good = good && problems.empty();
                }
            // each attire's movement: its own folder's "movement", else the wrestler folder's, else none (the game's
            // picks, by the fight values)
            std::vector<Movement> movements(attires);
            for (size_t k = 0; k < attires; ++k)
            {
                const vendetta_mods::Mod &modK = *sources[k].mod;
                WrestlerFiles &files = filesOf(modK);
                std::string where;
                const vendetta_mods::Json *data = files.part(sources[k].attireFolder, sources[k].folder, "movement", where);
                if (!data)
                    continue;
                std::vector<std::string> problems;
                if (!data->isObject())
                    problems.push_back("\"movement\" should be { ... }");
                else
                    readMovement(*data, movements[k], problems);
                movements[k].modName = modK.name;
                movements[k].wrestler = infos[k].name;
                if (toldParts.insert(where + "#movement").second)
                    for (const std::string &problem : problems)
                        std::cerr << "[wrestlers] " << modK.name << ": " << infos[k].name << ": " << where << ": \"movement\": "
                                  << problem << std::endl;
                good = good && problems.empty();
            }
            if (!good)
            {
                vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << name
                                         << " left out (every value must be in its wrestler.json)" << std::endl;
                return;
            }
            Wrestler w;
            w.modName = mod.name;
            w.name = name;
            for (const Source &source : sources)
                w.names.insert(upper(source.folder.substr(source.folder.find_last_of("/\\") + 1)));
            for (uint32_t k = 0; k < attires; ++k)
            {
                const vendetta_mods::Mod &mod = *sources[k].mod; // this attire's own mod and folders
                const std::string &folderK = sources[k].folder, &attireK = sources[k].attireFolder;
                const Info &info = infos[k];
                w.names.insert(upper(info.name));
                w.names.insert(upper(info.full));
                const uint32_t record = g_endRecord++;
                // the record it looks like: a game model named (its render and icon come with it), else "based
                // on"'s attire (Briggs' behind a model of its own)
                const GamePicks &picks = info.picks;
                const uint32_t looks = picks.model >= 0 ? static_cast<uint32_t>(picks.model)
                                                        : info.looksBase + std::min(k, info.looksCount - 1u);
                const uint32_t entry = vendetta_store::kCharacterTable + kRecordSize * record;
                std::memcpy(guest(entry), gameEntry(looks), kRecordSize);
                write32(entry + 0x00u, guestText(info.full));
                write32(entry + 0x04u, guestText(info.name));
                write32(entry + 0x08u, guestText(info.height));
                write32(entry + 0x0Cu, guestText(info.weight));
                write32(entry + 0x18u, kFirstLogoIndex + record - kFirstNewRecord);
                // a game wrestler's render / icon named: its number
                if (picks.render >= 0)
                    write32(entry + 0x10u, gameValue(picks.render, 0x10u));
                if (picks.icon >= 0)
                    write32(entry + 0x14u, gameValue(picks.icon, 0x14u));
                for (const auto &[part, picked] : {std::pair<const char *, int32_t>{"model", picks.model}, {"render", picks.render},
                                                   {"icon", picks.icon}, {"logo", picks.logo}})
                    if (picked >= 0)
                        std::cerr << "[wrestlers] " << mod.name << ": " << info.name << " (record " << record << "): its " << part
                                  << " " << pickText(picked) << " (from the game)" << std::endl;
                // its pictures: the attire's folder first, then the wrestler's
                AttirePictures pictures;
                pictures.gameRender = gameRenderOf(read32(entry + 0x10u));
                pictures.gameIcon = gameIconOf(read32(entry + 0x14u));
                if (picks.logo >= 0 && ownWrestler(static_cast<uint32_t>(picks.logo)))
                    pictures.logo = g_attirePictures[static_cast<uint32_t>(picks.logo) - kFirstNewRecord].logo; // one of the recomp's own: its file
                else if (picks.logo >= 0)
                    pictures.gameLogo = static_cast<int32_t>(gameLogo(picks.logo));
                const auto picture = [&](const char *fileName) -> std::filesystem::path
                {
                    std::error_code ec;
                    for (const std::string &folder : {attireK, folderK})
                        if (!folder.empty() && std::filesystem::is_regular_file(mod.folder / (folder + "/" + fileName), ec))
                            return vendetta_mods::modFile(mod, folder + "/" + fileName, "picture");
                    return {};
                };
                const uint32_t pictureNumber = kPictureBase + record - kFirstNewRecord;
                if (const std::filesystem::path png = picks.render >= 0 ? std::filesystem::path() : picture("render.png"); !png.empty())
                {
                    pictures.render = vendetta_pictures::add(png, 128u, 256u, 4u);
                    write32(entry + 0x10u, pictureNumber);
                }
                if (const std::filesystem::path png = picks.icon >= 0 ? std::filesystem::path() : picture("icon.png"); !png.empty())
                {
                    pictures.icon = vendetta_pictures::add(png, 64u, 64u, 4u);
                    pictures.shade = addShade(png);
                    write32(entry + 0x14u, pictureNumber);
                    if (k == 0)
                    {
                        // the grid shows every wrestler's first attire: read those from the start
                        vendetta_pictures::want(pictures.icon);
                        vendetta_pictures::want(pictures.shade);
                    }
                }
                if (const std::filesystem::path png = picks.logo >= 0 ? std::filesystem::path() : picture("logo.png"); !png.empty())
                    pictures.logo = vendetta_pictures::add(png, 128u, 64u, 4u);
                g_attirePictures.push_back(pictures);
                // its own model: the attire's folder first, then the wrestler's; its textures folder likewise
                {
                    ModelFile model;
                    model.modName = mod.name;
                    model.wrestler = info.name;
                    for (const std::string &folder : {attireK, folderK})
                    {
                        if (folder.empty() || picks.model >= 0)
                            continue;
                        if (model.model.empty())
                            for (const char *modelName : kModelNames)
                                if (std::filesystem::is_regular_file(mod.folder / (folder + "/" + modelName), ec))
                                {
                                    model.model = mod.folder / (folder + "/" + modelName);
                                    break;
                                }
                        if (model.textures.empty() && std::filesystem::is_directory(mod.folder / (folder + "/textures"), ec))
                            model.textures = mod.folder / (folder + "/textures");
                    }
                    // the record it looks like is one of the recomp's own wrestlers' (named as its model, or as
                    // "based on"): that one's model file, read in place
                    if (const ModelFile *his = model.model.empty() ? ownModel(static_cast<int32_t>(looks)) : nullptr)
                    {
                        model.model = his->model;
                        model.textures = his->textures;
                        std::cerr << "[wrestlers] " << mod.name << ": " << info.name << " (record " << record << "): "
                                  << gameRecordName(looks) << "'s model " << his->model.filename().string() << std::endl;
                    }
                    else if (!model.model.empty())
                        std::cerr << "[wrestlers] " << mod.name << ": " << info.name << " (record " << record << "): its own model "
                                  << model.model.filename().string() << std::endl;
                    else if (anyModel && picks.model < 0)
                        vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << info.name << ": attire " << k + 1
                                                 << " has no model of its own (another attire has): Briggs' model shows"
                                                 << std::endl;
                    g_modelFiles.push_back(model);
                }
                float sizeValue = info.size;
                std::memcpy(guest(vendetta_store::kSizeClasses + 4u * record), &sizeValue, 4);
                write32(vendetta_store::kVoiceMap + 4u * record,
                        info.voiceRow >= 0 ? static_cast<uint32_t>(info.voiceRow) : gameVoice(info.voiceBase));
                w.records.push_back(record);
                if (!movements[k].rows.empty())
                    g_movement[record] = movements[k];
                else
                    g_movement.erase(record);
                if (mod.standard)
                {
                    // kept as made here: what a file naming it as a game wrestler gets, whatever replaces it later
                    w.own = true;
                    std::memcpy(w.entries.emplace_back().data(), guest(entry), kRecordSize);
                    w.voices.push_back(read32(vendetta_store::kVoiceMap + 4u * record));
                }
                // the fight values and the moveset, each after the tag and size the game's own blocks have
                const uint32_t wpar = vendetta_store::allocate(vendetta_store::Area::Boot, 8u + kWparSize, "new wrestlers' fight values");
                const uint32_t wwaz = vendetta_store::allocate(vendetta_store::Area::Boot, kMovesetSize, "new wrestlers' movesets");
                if (wpar)
                {
                    std::memcpy(guest(wpar), "WPAR", 4);
                    write32(wpar + 4u, kWparSize);
                    std::memcpy(guest(wpar + 8u), fights[k].data(), kWparSize);
                }
                if (wwaz)
                {
                    std::memcpy(guest(wwaz), "WWAZ", 4);
                    write32(wwaz + 4u, 256u);
                    std::memcpy(guest(wwaz + 8u), movesets[k].data(), 256u);
                }
                w.wpar.push_back(wpar);
                w.wwaz.push_back(wwaz);
                g_slotFiles.push_back({mod.name, info.name, movesetFiles[k], "moveset", {record}});
            }
            g_newAttires.push_back(static_cast<uint32_t>(attires));
            g_firstAttires.push_back(w.records.front() - kFirstNewRecord);
            std::cerr << "[wrestlers] " << mod.name << ": " << full << " (" << name << "), records " << w.records.front()
                      << "-" << w.records.back() << " (" << attires << " attire" << (attires == 1 ? "" : "s")
                      << "), looks like " << gameRecordName(infos[0].looksBase)
                      << (infos[0].voiceRow >= 0 ? ", his own voice (row " + std::to_string(infos[0].voiceRow) + ")"
                                                 : ", sounds like " + gameRecordName(infos[0].voiceBase))
                      << std::endl;
            g_wrestlers.push_back(std::move(w));
        }

        // The mods' "new": { "wrestlers": [ "<folder>", ... ] } (the recomp's own content first); or, in a project
        // with its own list, the recomp's own and then the list's new slots.
        void readWrestlers()
        {
            const Roster *const roster = projectRoster();
            for (const vendetta_mods::Mod &mod : vendetta_mods::loadedMods())
            {
                if (roster && !mod.standard)
                    continue; // the project's own list says who is on Choose Fighter
                const vendetta_mods::Json *section = mod.manifest.find("new");
                const vendetta_mods::Json *list = section ? section->find("wrestlers") : nullptr;
                if (!list)
                    continue;
                if (!list->isArray())
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name << ": \"new\": \"wrestlers\" should be a list of folders" << std::endl;
                    continue;
                }
                for (const vendetta_mods::Json &item : list->items)
                {
                    if (!item.isString())
                        continue;
                    std::error_code ec;
                    // the attires: attires\1, \2, \3 in order, to the first missing or empty one (empty = no file read
                    // here); none = one attire from the wrestler folder's files
                    const auto hasFiles = [&](const std::string &folder)
                    {
                        for (const char *fileName : kAttireFiles)
                            if (std::filesystem::is_regular_file(mod.folder / (folder + "/" + fileName), ec))
                                return true;
                        return std::filesystem::is_directory(mod.folder / (folder + "/textures"), ec);
                    };
                    const auto attireFolder = [&](size_t n) { return item.text + "/attires/" + std::to_string(n); };
                    std::vector<std::string> attireFolders;
                    for (size_t n = 1; n <= kMaxAttireFolders; ++n)
                    {
                        const bool there = std::filesystem::is_directory(mod.folder / attireFolder(n), ec);
                        if (there && hasFiles(attireFolder(n)) && n <= 3u)
                        {
                            attireFolders.push_back(attireFolder(n));
                            continue;
                        }
                        if (there && n <= 3u)
                        {
                            const std::string old = oldFilesNote(mod, attireFolder(n));
                            vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << item.text << ": attires\\" << n
                                                     << " is skipped because it's empty (no files in it), and any after it"
                                                     << (old.empty() ? "" : " (" + old + ")") << std::endl;
                            break;
                        }
                        for (size_t later = n + (n <= 3u ? 1u : 0u); later <= kMaxAttireFolders; ++later)
                            if (std::filesystem::is_directory(mod.folder / attireFolder(later), ec))
                            {
                                vendetta_mods::problem() << "[wrestlers] " << mod.name << ": " << item.text << ": attires\\" << later
                                                         << " is skipped because "
                                                         << (n > 3u ? std::string("3 attires is the most for now")
                                                                    : "there's no attires\\" + std::to_string(n) +
                                                                          " (a new wrestler's attires are numbered 1, 2, 3 with no gaps)")
                                                         << std::endl;
                                break;
                            }
                        break;
                    }
                    if (attireFolders.empty())
                        attireFolders.push_back(std::string());
                    std::vector<Source> sources;
                    for (const std::string &attire : attireFolders)
                        sources.push_back({&mod, item.text, attire});
                    const size_t before = g_wrestlers.size();
                    const uint32_t number = mod.standard ? 0u : ++g_newSlotsAsked;
                    addWrestler(sources);
                    if (g_wrestlers.size() > before)
                        g_wrestlers.back().newSlot = number;
                }
            }
            if (roster)
            {
                g_newSlotsAsked = roster->newSlotsAsked;
                for (size_t i = 0; i < roster->newSlots.size(); ++i)
                {
                    std::vector<Source> sources;
                    for (const Place &place : roster->newSlots[i])
                        sources.push_back(place.source);
                    const size_t before = g_wrestlers.size();
                    addWrestler(sources);
                    if (g_wrestlers.size() > before)
                        g_wrestlers.back().newSlot = roster->newSlotNumbers[i];
                }
            }
        }

        // A folder holds something an attire uses
        bool hasAttireFiles(const vendetta_mods::Mod &mod, const std::string &folder)
        {
            std::error_code ec;
            for (const char *fileName : kAttireFiles)
                if (std::filesystem::is_regular_file(mod.folder / (folder + "/" + fileName), ec))
                    return true;
            return std::filesystem::is_directory(mod.folder / (folder + "/textures"), ec);
        }

        // A game wrestler's Choose Fighter slot, place by place: each place a mod's attire or one of his own (`placesFor`
        // answers once his attires are counted). A mod's attire in one of his own places is written into that attire's
        // own record in the store's copies, its story row in place (names, stats, pictures), its move data at the first
        // match: it plays wherever he does. Each file found (the attire's folder first, then its wrestler's) replaces
        // that part; what it doesn't bring stays the game's own. One mod's attire per record: the first to ask.
        // `who` asks (a mod, or the project with its own list: `listed`); `ownContent` = the recomp's own content asks.
        void placeWrestler(const std::string &gameName, const std::string &who, bool ownContent, bool listed,
                           const std::function<std::vector<Place>(uint32_t count)> &placesFor)
        {
            const std::string label = "[wrestlers] " + who + ": " + gameName;
            std::error_code ec;
            // the game wrestler: his first record by the game's own names, his attires by his unlock row; or one
            // of the recomp's own wrestlers (never by its own mod): its records, replaced by the same rules
            const std::string want = upper(gameName);
            uint32_t base = kMovesetRecords;
            for (uint32_t r = 0; r < kMovesetRecords && base == kMovesetRecords; ++r)
                if (g_gameNames[r].first == want || g_gameNames[r].second == want)
                    base = r;
            const Wrestler *const ownBase = base == kMovesetRecords && !ownContent ? ownWrestler(want) : nullptr;
            if (base == kMovesetRecords && !ownBase)
            {
                vendetta_mods::problem() << label << ": the game has no wrestler called that - skipped" << std::endl;
                vendetta_mods::blocking(who + (listed ? " has a slot for " : " replaces ") + gameName + ", who isn't in the game.");
                return;
            }
            uint32_t count = 0;
            if (ownBase)
            {
                base = ownBase->records.front();
                count = static_cast<uint32_t>(ownBase->records.size());
            }
            else
                while (count < 3u && static_cast<int32_t>(read32(kUnlockTable + 12u * base + 4u * count)) >= 0)
                    ++count;
            count = std::max(count, 1u);
            const std::string baseName = ownBase ? ownBase->name : g_gameNames[base].second;
            const size_t ownIndex = ownBase ? static_cast<size_t>(ownBase - g_wrestlers.data()) : 0u; // its place after the game's 44
            std::vector<Place> places = placesFor(count);
            for (auto it = places.begin(); it != places.end();)
                if (it->own > count)
                {
                    vendetta_mods::problem() << label << ": " << gameName << " has no attire " << it->own << " of his own - left out" << std::endl;
                    it = places.erase(it);
                }
                else
                    ++it;
            if (places.empty())
                return;
            // one attire, replaced (record = his own) or added (a new record, no story row)
            std::map<const vendetta_mods::Mod *, std::unique_ptr<WrestlerFiles>> fileSets; // each mod's files, read once
            const auto fill = [&](uint32_t n, const Source &source, uint32_t record, bool isAdded) -> bool
            {
                const vendetta_mods::Mod &mod = *source.mod; // this attire's own mod and folders
                const std::string &folder = source.folder, &attireFolder = source.attireFolder;
                const std::string label = "[wrestlers] " + mod.name + ": " + gameName;
                std::unique_ptr<WrestlerFiles> &fileSet = fileSets[&mod];
                if (!fileSet)
                    fileSet = std::make_unique<WrestlerFiles>(mod, label + ": ");
                WrestlerFiles &files = *fileSet;
                const std::string here = label + " attire " + std::to_string(n);
                if (const auto was = g_replaced.find(record); !isAdded && was != g_replaced.end())
                {
                    vendetta_mods::problem() << here << " is skipped: " << was->second.modName
                                             << " already replaces it (earlier in the load order)" << std::endl;
                    vendetta_mods::blocking(was->second.modName + " and " + mod.name + " both replace " + gameName +
                                            (n > 1u ? "'s attire " + std::to_string(n) : std::string()) + ".");
                    return false;
                }
                const auto find = [&](const char *fileName) -> std::string
                {
                    for (const std::string &f : {attireFolder, folder})
                        if (!f.empty() && std::filesystem::is_regular_file(mod.folder / (f + "/" + fileName), ec))
                            return f + "/" + fileName;
                    return {};
                };
                Replaced rep;
                rep.modName = mod.name;
                rep.gameName = gameName;
                const uint32_t entry = vendetta_store::kCharacterTable + kRecordSize * record;
                rep.unlockIndex = read32(entry + 0x18u);
                const uint32_t row =
                    !isAdded && rep.unlockIndex < kStoryRowCount ? kStoryRows + kStoryRowSize * rep.unlockIndex : 0u;
                std::vector<std::string> parts;
                std::string shown = baseName;
                bool identity = false;
                // an attire of one of the recomp's own wrestlers: what the mod doesn't bring stays that one's
                // files (its pictures by their ids, its model file, its moveset's file)
                const bool ownRecord = !isAdded && ownBase != nullptr;
                // wrestler.json's three parts, each the attire folder's, else the folder's, else the game's
                std::string where;
                // "profile": names, height, weight, size, voice, the story's comment (a value it leaves out
                // stays the game's)
                if (const vendetta_mods::Json *profile = files.part(attireFolder, folder, "profile", where);
                    profile || files.unreadable())
                {
                    if (!profile || !profile->isObject())
                        vendetta_mods::problem() << here << ": " << where
                                                 << (profile ? ": \"profile\" should be { ... }" : " can't be read")
                                                 << " - the game's names, size and voice stay" << std::endl;
                    else
                    {
                        const vendetta_mods::Json &j = *profile;
                        identity = true;
                        parts.push_back("names");
                        const auto put = [&](const char *key, uint32_t field, uint32_t rowField, const std::string &otherwise = {})
                        {
                            const std::string value = text(j, key, otherwise);
                            if (value.empty())
                                return;
                            const uint32_t address = guestText(value);
                            write32(entry + field, address);
                            if (row && rowField != ~0u)
                                write32(row + rowField, address);
                        };
                        const std::string name = text(j, "name");
                        put("name", 0x04u, 0x08u);
                        put("full name", 0x00u, 0x04u, name);
                        put("height", 0x08u, 0x0Cu);
                        put("weight", 0x0Cu, 0x10u);
                        if (const std::string comment = text(j, "story comment"); !comment.empty() && row)
                            write32(row, guestText(comment));
                        if (!name.empty())
                        {
                            shown = name;
                            rep.names.insert(upper(name));
                            rep.names.insert(upper(text(j, "full name", name)));
                        }
                        if (const std::string sizeText = upper(text(j, "size")); !sizeText.empty())
                        {
                            const float size = sizeText == "SHORT" ? 0.95f : sizeText == "TALL" ? 1.05f : 1.0f;
                            if (sizeText != "SHORT" && sizeText != "TALL" && sizeText != "NORMAL")
                                vendetta_mods::problem() << here << ": \"size\" is short, normal or tall - normal used" << std::endl;
                            std::memcpy(guest(vendetta_store::kSizeClasses + 4u * record), &size, 4);
                        }
                        if (const vendetta_mods::Json *voice = j.find("voice"))
                        {
                            if (const int32_t made = voiceRow(*voice, here, (mod.folder / where).parent_path()); made >= 0)
                                write32(vendetta_store::kVoiceMap + 4u * record, static_cast<uint32_t>(made));
                            else
                                vendetta_mods::problem() << here << ": his \"voice\" can't be made - the game's voice stays" << std::endl;
                        }
                        else if (const std::string soundsLike = text(j, "sounds like"); !soundsLike.empty())
                        {
                            uint32_t voiceBase = 0, voiceCount = 0;
                            if (gameWrestler(soundsLike, voiceBase, voiceCount))
                                write32(vendetta_store::kVoiceMap + 4u * record, gameVoice(voiceBase));
                            else
                                vendetta_mods::problem() << here << ": \"sounds like\" must name a game wrestler (\"" << soundsLike
                                                         << "\" isn't one) - the game's voice stays" << std::endl;
                        }
                    }
                }
                // "fight": its fight values, and the story's copy of its stats (x 10: story opponents fight
                // with these)
                if (const vendetta_mods::Json *data = files.part(attireFolder, folder, "fight", where);
                    data || files.unreadable())
                {
                    std::vector<std::string> problems;
                    std::array<uint8_t, kWparSize> fight{};
                    if (!data)
                        problems.push_back("can't be read");
                    else if (!data->isObject())
                        problems.push_back("\"fight\" should be { ... }");
                    else
                        packFight(*data, fight, problems);
                    for (const std::string &problem : problems)
                        vendetta_mods::problem() << here << ": " << where << ": " << (data ? "\"fight\": " : "") << problem
                                                 << std::endl;
                    if (!problems.empty())
                        vendetta_mods::problem() << here << ": the game's fight values stay" << std::endl;
                    else if ((rep.wpar = vendetta_store::allocate(vendetta_store::Area::Boot, 8u + kWparSize, "replaced attires' fight values")))
                    {
                        std::memcpy(guest(rep.wpar), "WPAR", 4);
                        write32(rep.wpar + 4u, kWparSize);
                        std::memcpy(guest(rep.wpar + 8u), fight.data(), kWparSize);
                        parts.push_back("fight values");
                        if (row)
                            if (const vendetta_mods::Json *stats = data->find("stats"))
                                for (uint32_t k = 0; k < 6u; ++k)
                                    if (const vendetta_mods::Json *v = stats->find(kStats[k]); isNumber(v))
                                        write32(row + 0x14u + 4u * k, static_cast<uint32_t>(v->number * 10.0));
                    }
                }
                // "moveset": its moves (a mod's moves by name go in at each match; edits go on top)
                if (const vendetta_mods::Json *data = files.part(attireFolder, folder, "moveset", where);
                    data || files.unreadable())
                {
                    std::vector<std::string> problems;
                    std::array<uint16_t, 128> moveset{};
                    if (!data)
                        problems.push_back("can't be read");
                    else if (!data->isObject())
                        problems.push_back("\"moveset\" should be { ... }");
                    else
                        readMoveset(*data, moveset, problems);
                    for (const std::string &problem : problems)
                        vendetta_mods::problem() << here << ": " << where << ": " << (data ? "\"moveset\": " : "") << problem
                                                 << std::endl;
                    if (!problems.empty())
                        vendetta_mods::problem() << here << ": the game's moves stay" << std::endl;
                    else if ((rep.wwaz = vendetta_store::allocate(vendetta_store::Area::Boot, kMovesetSize, "replaced attires' movesets")))
                    {
                        std::memcpy(guest(rep.wwaz), "WWAZ", 4);
                        write32(rep.wwaz + 4u, 256u);
                        std::memcpy(guest(rep.wwaz + 8u), moveset.data(), 256u);
                        if (ownRecord) // its own moveset's file no longer fills this attire at a match
                            for (SlotFile &was : g_slotFiles)
                                std::erase(was.records, record);
                        rep.slotFile = g_slotFiles.size();
                        g_slotFiles.push_back({mod.name, shown, vendetta_mods::modFile(mod, where, "wrestler"), "moveset", {record}});
                        parts.push_back("moves");
                    }
                }
                // "movement": its own stance, walking, run, block, dodge, pin and ring climbs (none: the game's picks)
                if (const vendetta_mods::Json *data = files.part(attireFolder, folder, "movement", where); data)
                {
                    std::vector<std::string> problems;
                    Movement movement;
                    movement.modName = mod.name;
                    movement.wrestler = shown;
                    if (!data->isObject())
                        problems.push_back("\"movement\" should be { ... }");
                    else
                        readMovement(*data, movement, problems);
                    for (const std::string &problem : problems)
                        vendetta_mods::problem() << here << ": " << where << ": \"movement\": " << problem << std::endl;
                    if (!problems.empty())
                        vendetta_mods::problem() << here << ": the game's movement stays" << std::endl;
                    else
                    {
                        g_movement[record] = movement;
                        parts.push_back("movement");
                    }
                }
                else
                    g_movement.erase(record);
                // the parts named from game wrestlers (attire.json): a render / icon is its number (the story's
                // row too), a model its DATA.BIN entry, a logo the one its unlock index gives
                const GamePicks picks = readPicks(mod, attireFolder, folder, here);
                if (picks.render >= 0)
                {
                    write32(entry + 0x10u, gameValue(picks.render, 0x10u));
                    if (row)
                        write32(row + 0x30u, gameValue(picks.render, 0x10u));
                    parts.push_back("render " + pickText(picks.render));
                }
                if (picks.icon >= 0)
                {
                    write32(entry + 0x14u, gameValue(picks.icon, 0x14u));
                    if (row)
                        write32(row + 0x34u, gameValue(picks.icon, 0x14u));
                    parts.push_back("icon " + pickText(picks.icon));
                }
                if (picks.logo >= 0)
                    parts.push_back("logo " + pickText(picks.logo));
                // a model named: a game wrestler's is its DATA.BIN entry (the game loads and draws it); one of
                // the recomp's own wrestlers' is that one's model file, drawn by our code as a mod's own
                const ModelFile *const namedModel = ownModel(picks.model);
                if (picks.model >= 0 && !ownWrestler(static_cast<uint32_t>(picks.model)))
                {
                    write32(entry + 0x1Cu, gameValue(picks.model, 0x1Cu));
                    rep.gameModel = true;
                }
                if (picks.model >= 0)
                    parts.push_back("model " + pickText(picks.model));
                // the pictures: drawn from the mod's files over the game's stand-ins, as a new wrestler's
                const std::string render = picks.render >= 0 ? std::string() : find("render.png");
                const std::string icon = picks.icon >= 0 ? std::string() : find("icon.png");
                const std::string logo = picks.logo >= 0 ? std::string() : find("logo.png");
                const bool newIdentity = identity || !render.empty() || !icon.empty() || picks.render >= 0 || picks.icon >= 0;
                const bool ownLogoNamed = picks.logo >= 0 && ownWrestler(static_cast<uint32_t>(picks.logo));
                if (!render.empty() || !icon.empty() || !logo.empty() || picks.logo >= 0 || (isAdded && (identity || picks.any())) ||
                    (ownRecord && newIdentity))
                {
                    AttirePictures pictures;
                    if (ownRecord)
                    {
                        // one of the recomp's own: its pictures stay where the mod brings none (the logo as a
                        // game wrestler's: gone with a new identity that has none)
                        pictures = g_attirePictures[record - kFirstNewRecord];
                        if (picks.logo >= 0 || (newIdentity && logo.empty()))
                            pictures.logo = 0u;
                    }
                    else
                    {
                        pictures.gameRender = gameRenderOf(read32(entry + 0x10u));
                        pictures.gameIcon = gameIconOf(read32(entry + 0x14u));
                    }
                    if (ownLogoNamed)
                        pictures.logo = g_attirePictures[static_cast<uint32_t>(picks.logo) - kFirstNewRecord].logo;
                    else if (picks.logo >= 0)
                        pictures.gameLogo = static_cast<int32_t>(gameLogo(picks.logo));
                    rep.pictures = static_cast<uint32_t>(g_attirePictures.size());
                    const uint32_t number = kPictureBase + rep.pictures;
                    if (ownRecord)
                    {
                        // its record shows this set from now on (a part named from a game wrestler keeps the
                        // number written above); its logo goes by this set's index
                        if (picks.render < 0)
                            write32(entry + 0x10u, number);
                        if (picks.icon < 0)
                            write32(entry + 0x14u, number);
                        rep.unlockIndex = kFirstLogoIndex + rep.pictures;
                        write32(entry + 0x18u, rep.unlockIndex);
                        if (n == 1u)
                            std::replace(g_firstAttires.begin(), g_firstAttires.end(), record - kFirstNewRecord, rep.pictures);
                    }
                    if (!render.empty())
                    {
                        pictures.render = vendetta_pictures::add(vendetta_mods::modFile(mod, render, "picture"), 128u, 256u, 4u);
                        write32(entry + 0x10u, number);
                        if (row)
                            write32(row + 0x30u, number);
                    }
                    if (!icon.empty())
                    {
                        const std::filesystem::path png = vendetta_mods::modFile(mod, icon, "picture");
                        pictures.icon = vendetta_pictures::add(png, 64u, 64u, 4u);
                        pictures.shade = addShade(png);
                        write32(entry + 0x14u, number);
                        if (row)
                            write32(row + 0x34u, number);
                        if (n == 1u)
                        {
                            // the grid shows every wrestler's first attire: read it from the start
                            vendetta_pictures::want(pictures.icon);
                            vendetta_pictures::want(pictures.shade);
                        }
                    }
                    if (!logo.empty())
                        pictures.logo = vendetta_pictures::add(vendetta_mods::modFile(mod, logo, "picture"), 128u, 64u, 4u);
                    // attire 1's render and logo read from the start too (Choose Fighter opens with the cursor
                    // on Briggs: his replacement's picture is ready at the first draw, as the icons are)
                    for (uint32_t id : {pictures.render, pictures.logo})
                        if (id && n == 1u)
                            vendetta_pictures::want(id);
                    g_attirePictures.push_back(pictures);
                    if (!render.empty() || !icon.empty() || !logo.empty())
                        parts.push_back("pictures");
                    if (isAdded)
                    {
                        // an added attire's logo by its own index (past the game's 60: the logo hook answers it)
                        rep.unlockIndex = kFirstLogoIndex + rep.pictures;
                        write32(entry + 0x18u, rep.unlockIndex);
                    }
                }
                identity = identity || !render.empty() || !icon.empty() || picks.render >= 0 || picks.icon >= 0;
                rep.noLogo = identity && logo.empty() && picks.logo < 0;
                // the model: the attire's folder first, then the folder's; its textures folder likewise
                rep.model.modName = mod.name;
                rep.model.wrestler = shown;
                for (const std::string &f : {attireFolder, folder})
                {
                    if (f.empty() || picks.model >= 0)
                        continue;
                    if (rep.model.model.empty())
                        for (const char *modelName : kModelNames)
                            if (std::filesystem::is_regular_file(mod.folder / (f + "/" + modelName), ec))
                            {
                                rep.model.model = mod.folder / (f + "/" + modelName);
                                break;
                            }
                    if (rep.model.textures.empty() && std::filesystem::is_directory(mod.folder / (f + "/textures"), ec))
                        rep.model.textures = mod.folder / (f + "/textures");
                }
                if (rep.model.model.empty() && namedModel)
                {
                    rep.model.model = namedModel->model;
                    rep.model.textures = namedModel->textures;
                }
                else if (!rep.model.model.empty())
                    parts.push_back("model " + rep.model.model.filename().string());
                if (parts.empty() && !isAdded)
                {
                    vendetta_mods::problem() << here << ": nothing in the folder replaces anything - skipped" << std::endl;
                    return false;
                }
                std::string joined;
                for (const std::string &part : parts)
                    joined += (joined.empty() ? "" : ", ") + part;
                std::cerr << here << " (record " << record << ") " << (isAdded ? "added" : "replaced") << ": "
                          << (joined.empty() ? std::string("as attire 1") : joined) << std::endl;
                g_replaced.emplace(record, std::move(rep));
                return true;
            };
            // a mod's attire in one of his own places: written into that record
            for (size_t i = 0; i < places.size() && i < count; ++i)
                if (!places[i].own)
                    fill(static_cast<uint32_t>(i) + 1u, places[i].source, base + static_cast<uint32_t>(i), false);
            // his slot as it is: each place his attire of that place (replaced or his own), all of them or the first few
            bool plain = places.size() <= count;
            for (size_t i = 0; i < places.size() && plain; ++i)
                plain = !places[i].own || places[i].own == i + 1u;
            if (plain)
            {
                if (places.size() < count)
                {
                    g_caps[base] = static_cast<uint32_t>(places.size());
                    std::cerr << label << ": " << places.size() << " of his " << count << " attires on Choose Fighter (Story keeps them all)" << std::endl;
                }
                return;
            }
            // other than that (attires he doesn't have, or one of his own in another place): his slot moves to new
            // records, one per place (one of the recomp's own wrestlers: its slot after the game's 44, written when the
            // grid is built)
            uint32_t slot = kGameSlots;
            for (uint32_t s = 0; s < kGameSlots && slot == kGameSlots && !ownBase; ++s)
                if (read32(vendetta_store::kSelectGrid + 8u * s) == base)
                    slot = s;
            const bool noSlot = slot == kGameSlots && !ownBase;
            if (ownBase)
                slot = kGameSlots + static_cast<uint32_t>(ownIndex);
            if (noSlot || std::any_of(g_moved.begin(), g_moved.end(), [&](const Moved &m) { return m.base == base; }))
            {
                vendetta_mods::problem() << label << ": " << (listed ? "his slot stays as it is (" : "the added attires are skipped (")
                                         << (noSlot ? "he has no Choose Fighter slot" : "another mod already adds his")
                                         << ")" << std::endl;
                return;
            }
            Moved m;
            m.base = base;
            m.gameCount = count;
            m.slot = slot;
            m.first = g_endRecord;
            const auto newRecord = [&](uint32_t from, bool pristine)
            {
                const uint32_t record = g_endRecord++;
                std::memcpy(guest(vendetta_store::kCharacterTable + kRecordSize * record),
                            guest(vendetta_store::kCharacterTable + kRecordSize * from), kRecordSize);
                write32(vendetta_store::kSizeClasses + 4u * record, read32(vendetta_store::kSizeClasses + 4u * from));
                write32(vendetta_store::kVoiceMap + 4u * record, read32(vendetta_store::kVoiceMap + 4u * from));
                if (pristine)
                {
                    // his own attire as the game has it (a mod's attire is in that record now)
                    std::memcpy(guest(vendetta_store::kCharacterTable + kRecordSize * record), guest(kGameCharacters + kRecordSize * from),
                                kRecordSize);
                    write32(vendetta_store::kSizeClasses + 4u * record, read32(kGameSizes + 4u * from));
                    write32(vendetta_store::kVoiceMap + 4u * record, read32(kGameVoices + 4u * from));
                }
                ModelFile model; // g_modelFiles stays one entry per record from 63
                const auto rep = pristine ? g_replaced.end() : g_replaced.find(from);
                if (rep != g_replaced.end())
                    model = rep->second.model;
                if (rep != g_replaced.end() && rep->second.slotFile != SIZE_MAX)
                    g_slotFiles[rep->second.slotFile].records.push_back(record);
                else if (ownWrestler(from))
                {
                    // one of the recomp's own attires with its own moveset still: that moveset's file fills the copy too
                    for (SlotFile &file : g_slotFiles)
                        if (std::find(file.records.begin(), file.records.end(), from) != file.records.end())
                        {
                            file.records.push_back(record);
                            break;
                        }
                }
                // ... and its own model file where the replacement brings none
                if (model.model.empty() && !(rep != g_replaced.end() && rep->second.gameModel))
                    if (const ModelFile *his = ownModel(static_cast<int32_t>(from)))
                        model = *his;
                g_modelFiles.push_back(model);
                return record;
            };
            for (size_t i = 0; i < places.size(); ++i)
            {
                const Place &place = places[i];
                if (place.own || i < count)
                {
                    // a copy of one of his own attires as it now is (replaced or the game's); or, when a mod's attire is in
                    // that one's own place and he is wanted in another, as the game has it
                    const uint32_t from = base + (place.own ? place.own - 1u : static_cast<uint32_t>(i));
                    const bool pristine = place.own && place.own != i + 1u && base < kGameRecords && g_replaced.count(from) != 0u;
                    newRecord(from, pristine);
                    m.sources.push_back(from);
                    m.pristine.push_back(pristine);
                    continue;
                }
                // an attire he doesn't have
                const uint32_t record = newRecord(m.first, false);
                m.sources.push_back(m.sources.front());
                m.pristine.push_back(m.pristine.front());
                fill(static_cast<uint32_t>(i) + 1u, place.source, record, true);
                // what it doesn't bring comes from his attire 1 as it now is (replaced or the game's): the
                // names, pictures, size, voice and move data were copied with the record; a mod model and its
                // per-match moveset file here
                const auto first = m.pristine.front() ? g_replaced.end() : g_replaced.find(m.sources.front());
                if (const auto own = g_replaced.find(record); own != g_replaced.end() && first != g_replaced.end())
                {
                    if (own->second.model.model.empty() && !own->second.gameModel)
                        own->second.model = first->second.model;
                    if (!own->second.wwaz && first->second.slotFile != SIZE_MAX)
                        g_slotFiles[first->second.slotFile].records.push_back(record);
                }
                if (const auto own = g_replaced.find(record); own != g_replaced.end() && ownBase)
                {
                    // one of the recomp's own wrestlers: what neither brings is its attire 1's own file (the
                    // copy of attire 1, m.first, has them)
                    if (own->second.model.model.empty() && !own->second.gameModel &&
                        !g_modelFiles[m.first - kFirstNewRecord].model.empty())
                        own->second.model = g_modelFiles[m.first - kFirstNewRecord];
                    if (!own->second.wwaz)
                        for (SlotFile &file : g_slotFiles)
                            if (std::find(file.records.begin(), file.records.end(), m.first) != file.records.end() &&
                                std::find(file.records.begin(), file.records.end(), record) == file.records.end())
                                file.records.push_back(record);
                }
            }
            m.count = g_endRecord - m.first;
            write32(vendetta_store::kSelectGrid + 8u * slot, m.first);
            std::cerr << label << ": " << m.count << " attires on Choose Fighter (records " << m.first << "-" << g_endRecord - 1u
                      << (ownBase ? ")" : "; Story and Survival keep his own)") << std::endl;
            g_moved.push_back(std::move(m));
        }

        // The mods' "replace": { "wrestlers": { "<game wrestler>": "<folder>" } }: each attire folder (attires\N, any of
        // the game wrestler's own attires in any mix; the folder itself, when it has none, is attire 1) replaces that
        // attire; folders past his own add attires. In a project with its own list the list says it instead.
        void readReplacements()
        {
            if (const Roster *const roster = projectRoster())
            {
                // the project's own list: each slot it names, place by place
                const std::string who = vendetta_mods::currentProject()->name;
                for (const auto &[gameName, places] : roster->slots)
                    placeWrestler(gameName, who, false, true, [&](uint32_t) { return places; });
                return;
            }
            for (const vendetta_mods::Mod &mod : vendetta_mods::loadedMods())
            {
                const vendetta_mods::Json *section = mod.manifest.find("replace");
                const vendetta_mods::Json *list = section ? section->find("wrestlers") : nullptr;
                if (!list)
                    continue;
                if (!list->isObject())
                {
                    vendetta_mods::problem() << "[wrestlers] " << mod.name
                                             << ": \"replace\": \"wrestlers\" should be { \"<game wrestler>\": \"<folder>\" }" << std::endl;
                    continue;
                }
                for (const auto &[gameName, folderValue] : list->members)
                {
                    const std::string label = "[wrestlers] " + mod.name + ": " + gameName;
                    std::error_code ec;
                    if (!folderValue.isString() || folderValue.text.empty() ||
                        !std::filesystem::is_directory(mod.folder / folderValue.text, ec))
                    {
                        vendetta_mods::problem() << label << ": the replacement's folder isn't in the mod - skipped" << std::endl;
                        continue;
                    }
                    const std::string folder = folderValue.text;
                    // his attires by the mod's folders: each of his own a folder replaces, then the ones it adds
                    placeWrestler(gameName, mod.name, mod.standard, false, [&](uint32_t count)
                    {
                        std::vector<std::pair<uint32_t, std::string>> spots; // (attire 1-3, its folder; "" = the folder itself)
                        std::vector<std::pair<uint32_t, std::string>> added; // attires he doesn't have, after his own
                        bool anyAttireFolder = false;
                        for (uint32_t n = 1; n <= kMaxAttireFolders; ++n)
                        {
                            const std::string attire = folder + "/attires/" + std::to_string(n);
                            if (!std::filesystem::is_directory(mod.folder / attire, ec))
                                continue;
                            anyAttireFolder = true;
                            if (!hasAttireFiles(mod, attire))
                            {
                                const std::string old = oldFilesNote(mod, attire);
                                vendetta_mods::problem() << label << ": attires\\" << n << " is skipped because it's empty (no files in it)"
                                                         << (old.empty() ? "" : " (" + old + ")") << std::endl;
                            }
                            else if (n <= count)
                                spots.emplace_back(n, attire);
                            else if (n > 3u)
                                vendetta_mods::problem() << label << ": attires\\" << n << " is skipped because 3 attires is the most for now"
                                                         << std::endl;
                            else if (n != count + added.size() + 1u)
                                vendetta_mods::problem() << label << ": attires\\" << n << " is skipped because there's no attires\\"
                                                         << count + added.size() + 1u << " (" << gameName << " has " << count
                                                         << " in the game; added attires follow on with no gaps)" << std::endl;
                            else
                                added.emplace_back(n, attire);
                        }
                        if (!anyAttireFolder)
                            spots.emplace_back(1u, std::string()); // no attire folders: the folder itself is attire 1
                        std::vector<Place> places;
                        for (uint32_t n = 1; n <= count; ++n)
                        {
                            Place place;
                            place.own = n; // his own, unless a folder replaces it
                            for (const auto &[spot, attire] : spots)
                                if (spot == n)
                                {
                                    place.own = 0u;
                                    place.source = {&mod, folder, attire};
                                }
                            places.push_back(place);
                        }
                        for (const auto &[n, attire] : added)
                        {
                            Place place;
                            place.source = {&mod, folder, attire};
                            places.push_back(place);
                        }
                        return places;
                    });
                }
            }
        }

        // A slot named in "fighter order" / "fighter starts": the slot as built (0-43 the game's: a game wrestler by his name
        // as "roster" names him; 44 on: one of the recomp's own by its name, a new slot as { "new slot": n }). -1: not a
        // slot (or a new slot named in the starts); -2: a new slot asked for that couldn't be made (its problem is told)
        int builtSlotNamed(const vendetta_mods::Json &item, bool newSlots, std::string &label)
        {
            if (item.isString())
            {
                label = item.text;
                uint32_t base = 0, attires = 0;
                if (!gameWrestler(item.text, base, attires))
                    return -1;
                if (base < kGameRecords)
                {
                    for (uint32_t k = 0; k < kGameSlots; ++k)
                        if (read32(kGameGrid + 8u * k) == base)
                            return static_cast<int>(k);
                    return -1;
                }
                for (size_t i = 0; i < g_wrestlers.size(); ++i)
                    if (g_wrestlers[i].own && g_wrestlers[i].records.front() == base)
                        return static_cast<int>(kGameSlots + i);
                return -1;
            }
            const vendetta_mods::Json *const n = item.isObject() ? item.find("new slot") : nullptr;
            label = isNumber(n) ? "new slot " + std::to_string(static_cast<long long>(n->number)) : std::string("?");
            if (!newSlots || !isNumber(n) || n->number < 1.0 || n->number != std::floor(n->number) || n->number > g_newSlotsAsked)
                return -1;
            for (size_t i = 0; i < g_wrestlers.size(); ++i)
                if (g_wrestlers[i].newSlot == static_cast<uint32_t>(n->number))
                    return static_cast<int>(kGameSlots + i);
            return -2;
        }

        // The project's "fighter order" and "fighter starts" (project.json):
        //   "fighter order":  [ "CARLA", "S-WORD", { "new slot": 2 }, ... ]   Choose Fighter's slots in this order (top of
        //                     column 1, its bottom, then column 2 ...); the slots it leaves out follow in their own order
        //   "fighter starts": [ "TANK", "SPIDER", "BRIGGS", "PROOF" ]        the four wrestlers the cursors start on
        // A name twice or not a slot stops the project. Returns the slots as built, in the new order (`built` of them).
        std::vector<uint32_t> fighterOrder(uint32_t built)
        {
            std::vector<uint32_t> order;
            const vendetta_mods::Project *const project = vendetta_mods::currentProject();
            const vendetta_mods::Json *const list = project ? project->manifest.find("fighter order") : nullptr;
            const vendetta_mods::Json *const starts = project ? project->manifest.find("fighter starts") : nullptr;
            const auto bad = [&](const std::string &why, const std::string &forPlayer)
            {
                vendetta_mods::problem() << "[wrestlers] " << project->name << ": " << why << std::endl;
                vendetta_mods::blocking(project->name + ": " + forPlayer);
            };
            std::vector<bool> placed(built, false);
            if (list && !list->isArray())
                bad("\"fighter order\" should be a list of slots", "its fighter order can't be read.");
            else if (list)
                for (const vendetta_mods::Json &item : list->items)
                {
                    std::string label;
                    const int slot = builtSlotNamed(item, true, label);
                    if (slot == -2)
                    {
                        vendetta_mods::problem() << "[wrestlers] " << project->name << ": \"fighter order\": " << label
                                                 << " wasn't made: left out" << std::endl;
                        continue;
                    }
                    if (slot < 0 || static_cast<uint32_t>(slot) >= built)
                    {
                        bad("\"fighter order\": \"" + label + "\" isn't a Choose Fighter slot",
                            "its fighter order names " + label + ", which isn't on Choose Fighter.");
                        continue;
                    }
                    if (placed[static_cast<size_t>(slot)])
                    {
                        bad("\"fighter order\": " + label + " is in it twice", "its fighter order has " + label + " twice.");
                        continue;
                    }
                    placed[static_cast<size_t>(slot)] = true;
                    order.push_back(static_cast<uint32_t>(slot));
                }
            for (uint32_t s = 0; s < built; ++s)
                if (!placed[s])
                    order.push_back(s);
            // the four starts, as built (the game's slots 6-9 when not named)
            std::array<uint32_t, 4> startsBuilt = {6u, 7u, 8u, 9u};
            if (starts)
            {
                bool good = starts->isArray() && starts->items.size() == 4u;
                if (!good)
                    bad("\"fighter starts\" should be a list of 4 wrestlers", "its fighter starts should be 4 wrestlers.");
                std::set<int> seen;
                for (size_t i = 0; good && i < 4u; ++i)
                {
                    std::string label;
                    const int slot = builtSlotNamed(starts->items[i], false, label);
                    if (slot < 0)
                    {
                        bad("\"fighter starts\": \"" + label + "\" isn't a game wrestler or one of the recomp's own",
                            "its fighter starts name " + label + ", which can't be a start.");
                        good = false;
                    }
                    else if (!seen.insert(slot).second)
                    {
                        bad("\"fighter starts\": " + label + " is in it twice", "its fighter starts have " + label + " twice.");
                        good = false;
                    }
                    else
                        startsBuilt[i] = static_cast<uint32_t>(slot);
                }
                if (!good)
                    startsBuilt = {6u, 7u, 8u, 9u};
            }
            g_ownStarts = list || starts;
            for (size_t i = 0; i < 4u; ++i)
                g_startSlots[i] = static_cast<uint32_t>(std::find(order.begin(), order.end(), startsBuilt[i]) - order.begin());
            if (g_ownStarts)
            {
                std::cerr << "[wrestlers] " << project->name << "'s own order: " << (list && list->isArray() ? list->items.size() : 0u)
                          << " slot(s) named first; the cursors start on slots";
                for (uint32_t s : g_startSlots)
                    std::cerr << " " << s + 1u;
                std::cerr << std::endl;
            }
            return order;
        }

        // The tables the game's code reads, copied (with room) and the mods' wrestlers added; Choose Fighter's size.
        void buildTables()
        {
            const uint32_t room = 0x00900000u - (vendetta_store::kCharacterTable - vendetta_store::kFixedArea);
            if (!vendetta_store::fixed(vendetta_store::kCharacterTable - vendetta_store::kFixedArea, room, "roster tables"))
                return;
            std::memcpy(guest(vendetta_store::kCharacterTable), guest(kGameCharacters), kRecordSize * kGameRecords);
            std::memcpy(guest(vendetta_store::kSelectGrid), guest(kGameGrid), 8u * kGameSlots);
            std::memcpy(guest(vendetta_store::kSizeClasses), guest(kGameSizes), 4u * kGameRecords);
            std::memcpy(guest(vendetta_store::kVoiceMap), guest(kGameVoices), 4u * kGameRecords);
            std::memcpy(guest(vendetta_store::kVoiceTable), guest(kGameVoiceTable), kVoiceRowSize * kGameVoiceRows);
            g_voiceRows = kGameVoiceRows;
            g_gameNames.clear();
            for (uint32_t record = 0; record < kGameRecords; ++record)
                g_gameNames.emplace_back(upper(guestString(read32(kGameCharacters + kRecordSize * record))),
                                         upper(guestString(read32(kGameCharacters + kRecordSize * record + 4u))));
            readWrestlers();
            g_newEnd = g_endRecord;
            readReplacements();
            uint32_t slot = kGameSlots;
            for (const Wrestler &w : g_wrestlers)
            {
                // (one of the recomp's own given attires by a mod: its slot shows the records that hold them all)
                const auto moved = std::find_if(g_moved.begin(), g_moved.end(), [&](const Moved &m) { return m.base == w.records.front(); });
                const uint32_t attires = moved != g_moved.end() ? moved->count : static_cast<uint32_t>(w.records.size());
                write32(vendetta_store::kSelectGrid + 8u * slot, moved != g_moved.end() ? moved->first : w.records.front());
                write32(vendetta_store::kSelectGrid + 8u * slot + 4u, attires);
                g_newAttires[slot - kGameSlots] = attires;
                ++slot;
            }
            // the project's own order: the entries moved, and each slot's description (what it was as built) with it
            g_slotOrigin = fighterOrder(slot);
            if (!std::is_sorted(g_slotOrigin.begin(), g_slotOrigin.end()))
            {
                std::vector<uint8_t> built(guest(vendetta_store::kSelectGrid), guest(vendetta_store::kSelectGrid) + 8u * slot);
                for (uint32_t s = 0; s < slot; ++s)
                    std::memcpy(guest(vendetta_store::kSelectGrid + 8u * s), built.data() + 8u * g_slotOrigin[s], 8u);
                for (Moved &m : g_moved)
                    m.slot = static_cast<uint32_t>(std::find(g_slotOrigin.begin(), g_slotOrigin.end(), m.slot) - g_slotOrigin.begin());
                // the pictures read ahead around a tile: the new wrestlers in the grid's order
                std::vector<uint32_t> firsts;
                for (uint32_t from : g_slotOrigin)
                    if (from >= kGameSlots && from - kGameSlots < g_firstAttires.size())
                        firsts.push_back(g_firstAttires[from - kGameSlots]);
                g_firstAttires = std::move(firsts);
            }
            if (slot % 2u)
            {
                // an odd count: an empty slot ends the last column (no attires: a locked tile nobody can pick)
                write32(vendetta_store::kSelectGrid + 8u * slot, 0u);
                write32(vendetta_store::kSelectGrid + 8u * slot + 4u, 0u);
                g_newAttires.push_back(0u);
                g_slotOrigin.push_back(slot);
                ++slot;
            }
            g_slots = slot;
            if (const char *poison = std::getenv("VENDETTA_ANIM_POISON"); poison && *poison && *poison != '0')
            {
                // the test that nothing still reads the game's own tables: 0xFF over them (the copies are what counts)
                std::memset(guest(kGameCharacters), 0xFF, kRecordSize * kGameRecords);
                std::memset(guest(kGameGrid), 0xFF, 8u * kGameSlots);
                std::memset(guest(kGameSizes), 0xFF, 4u * kMovesetRecords);
                std::memset(guest(kGameVoices), 0xFF, 4u * kGameRecords);
                std::memset(guest(kGameVoiceTable), 0xFF, kVoiceRowSize * kGameVoiceRows);
            }
            write32(kGridSizeWord, g_slots);
            write32(kLastScrollWord, g_slots - kWindow);
            if (vendetta_mods::detailLog())
                // every slot that isn't the game's own as it was: who is in it, place by place (with everything unlocked)
                for (uint32_t s = 0; s < g_slots; ++s)
                {
                    const uint32_t base = read32(vendetta_store::kSelectGrid + 8u * s), from = g_slotOrigin[s];
                    uint32_t count = from < kGameSlots ? 0u : g_newAttires[from - kGameSlots];
                    for (const Moved &m : g_moved)
                        if (m.slot == s)
                            count = m.count;
                    if (!count && from < kGameSlots)
                    {
                        while (count < 3u && static_cast<int32_t>(read32(kUnlockTable + 12u * base + 4u * count)) >= 0)
                            ++count;
                        count = std::max(count, 1u);
                        if (const auto cap = g_caps.find(base); cap != g_caps.end())
                            count = std::min(count, cap->second);
                    }
                    bool changed = from != s || from >= kGameSlots || base >= kGameRecords || g_caps.count(base) != 0u;
                    std::string who;
                    for (uint32_t k = 0; k < count; ++k)
                    {
                        changed = changed || g_replaced.count(base + k) != 0u;
                        who += (k ? ", " : "") + guestString(read32(vendetta_store::kCharacterTable + kRecordSize * (base + k) + 4u)) +
                               " (record " + std::to_string(base + k) + ")";
                    }
                    if (changed && count)
                        std::cerr << "[wrestlers] Choose Fighter slot " << s + 1u << ": " << who << std::endl;
                }
            if (!g_wrestlers.empty())
                std::cerr << "[wrestlers] " << g_wrestlers.size() << " new wrestler(s), records " << kFirstNewRecord << "-"
                          << g_endRecord - 1u << "; Choose Fighter has " << g_slots << " slots" << std::endl;
        }

        // The move data: the game's boot fills it in place (its loader builds the address through a patched lui, so the
        // struct is read at boot into the store's copy and the original stays empty). Once it holds the moves (checked
        // at every match load and init until then): records 59 to 62 take record 0's entry (the match setup turns them
        // into Briggs anyway); each new attire its own fight values and moveset, pointed at the way the game points at
        // its own (at the payload, or at the tag before it).
        void completeMoveData(uint32_t ra)
        {
            const uint32_t md = vendetta_store::kMoveData;
            if (g_moveDataReady)
                return;
            if (read32(md + 8u) == 0u)
            {
                vendetta_mods::problem() << "[wrestlers] a match began before the move data was read (ra 0x" << std::hex << ra << std::dec
                          << ")" << std::endl;
                return;
            }
            g_moveDataReady = true;
            for (uint32_t r = kMovesetRecords; r < kFirstNewRecord; ++r)
                std::memcpy(guest(md + kPairs + 16u * r), guest(md + kPairs), 16u);
            const bool wparTagged = std::memcmp(guest(read32(md + kPairs + 4u)), "WPAR", 4) == 0;
            const bool wwazTagged = std::memcmp(guest(read32(md + kPairs + 0xCu)), "WWAZ", 4) == 0;
            for (const Wrestler &w : g_wrestlers)
                for (size_t k = 0; k < w.records.size(); ++k)
                {
                    const uint32_t pair = md + kPairs + 16u * w.records[k];
                    std::memcpy(guest(pair), guest(md + kPairs), 16u);
                    if (w.wpar[k])
                        write32(pair + 0x4u, w.wpar[k] + (wparTagged ? 0u : 8u));
                    if (w.wwaz[k])
                        write32(pair + 0xCu, w.wwaz[k] + (wwazTagged ? 0u : 8u));
                }
            // (a replaced attire is a game wrestler's or one of the recomp's own wrestlers', before g_newEnd; an added
            // one comes after it and starts from a copy)
            const auto replacedPairs = [&](bool added)
            {
                for (const auto &[record, rep] : g_replaced)
                {
                    if ((record >= g_newEnd) != added)
                        continue;
                    const uint32_t pair = md + kPairs + 16u * record;
                    if (rep.wpar)
                        write32(pair + 0x4u, rep.wpar + (wparTagged ? 0u : 8u));
                    if (rep.wwaz)
                        write32(pair + 0xCu, rep.wwaz + (wwazTagged ? 0u : 8u));
                }
            };
            // (a moved slot's copy of his own attire as the game has it: taken before the replacements are written)
            for (const Moved &m : g_moved)
                for (uint32_t k = 0; k < m.count; ++k)
                    if (m.pristine[k])
                        std::memcpy(guest(md + kPairs + 16u * (m.first + k)), guest(md + kPairs + 16u * m.sources[k]), 16u);
            replacedPairs(false);
            for (const Moved &m : g_moved)
                for (uint32_t k = 0; k < m.count; ++k)
                    if (!m.pristine[k])
                        std::memcpy(guest(md + kPairs + 16u * (m.first + k)), guest(md + kPairs + 16u * m.sources[k]), 16u);
            replacedPairs(true);
            if (!g_wrestlers.empty() || !g_replaced.empty())
                std::cerr << "[wrestlers] the new and replaced attires' fight values and movesets are in (the game points at "
                          << "its own " << (wparTagged ? "tags" : "payloads") << " / " << (wwazTagged ? "tags" : "payloads") << ")"
                          << std::endl;
        }

        void returnToCaller(R5900Context *ctx) { ctx->pc = getRegU32(ctx, 31); }

        uint32_t slotBase(uint32_t slot) { return read32(vendetta_store::kSelectGrid + 8u * slot); }
        uint32_t slotAttires(uint32_t slot) { return read32(vendetta_store::kSelectGrid + 8u * slot + 4u); }

        // FUN_00151418: an earlier player already picked this wrestler (front end +0x34[i] for i < +0x1C).
        bool taken(uint32_t fe, uint32_t base)
        {
            const uint32_t players = read32(fe + 0x1Cu);
            for (uint32_t i = 0; i < players && i < 4u; ++i)
                if (read32(fe + 0x34u + 4u * i) == base)
                    return true;
            return false;
        }

        bool pickable(uint32_t fe, uint32_t slot) { return slot < g_slots && !taken(fe, slotBase(slot)) && slotAttires(slot) != 0u; }

        void recount(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t counts = getRegU32(ctx, 4); // 63 attire counts by base record
            for (uint32_t slot = 0; slot < g_slots; ++slot)
            {
                const uint32_t base = slotBase(slot), from = slot < g_slotOrigin.size() ? g_slotOrigin[slot] : slot;
                uint32_t attires = from < kGameSlots ? (base < kGameRecords ? read32(counts + 4u * base) : 0u)
                                                     : g_newAttires[from - kGameSlots];
                // a moved slot: his own attires as the save unlocks them; with all of them, the added ones too
                for (const Moved &m : g_moved)
                    if (m.slot == slot)
                    {
                        // (the counts are the game's 63 records': one of the recomp's own wrestlers is never locked)
                        const uint32_t unlocked = m.base < kGameRecords ? read32(counts + 4u * m.base) : m.gameCount;
                        attires = unlocked >= m.gameCount ? m.count : std::min(unlocked, m.count);
                    }
                // a slot shown with fewer than his own: the first few, as far as the save unlocks them
                if (const auto cap = g_caps.find(base); from < kGameSlots && cap != g_caps.end())
                    attires = std::min(attires, cap->second);
                write32(vendetta_store::kSelectGrid + 8u * slot + 4u, attires);
            }
            // a player's cursor start: the game's is the first of slots 6-9 not taken, set by Choose Fighter itself when a
            // player's turn begins (the recount follows at once: the eight returns), or as slot 7 (cursor 6, scroll 0) by
            // whatever opens the screen (User Setup FUN_00148120 0x1484BC / 0x148834, FUN_0014da00 0x14DC00 / 0x14DC84,
            // FUN_00146518 0x14684C; no recount after: their stores are hooked below, and the screen's first picture's
            // recount, Choose Fighter's per-picture one, places the cursor). With a project's own order or starts: the first of its four
            // not taken nor locked, else the first slot that can be picked, put in the window by the game's own rule
            // (Random's: s < 20 the cursor s, scroll 0; else scroll min(s - 2, the last scroll), the cursor s - scroll)
            const uint32_t ra = getRegU32(ctx, 31);
            const uint32_t fe = getRegU32(ctx, 17); // s1: Choose Fighter's front end
            const bool picture = ra == kPictureReturns[0] || ra == kPictureReturns[1];
            const bool opened = g_opened && picture && read32(fe + 0x74u) == 6u && read32(fe + 0x78u) == 0u;
            if (picture)
                g_opened = false;
            if (g_ownStarts && (opened || std::find(std::begin(kStartReturns), std::end(kStartReturns), ra) != std::end(kStartReturns)))
            {
                uint32_t start = g_slots;
                for (uint32_t s : g_startSlots)
                    if (start == g_slots && pickable(fe, s))
                        start = s;
                for (uint32_t s = 0; s < g_slots && start == g_slots; ++s)
                    if (pickable(fe, s))
                        start = s;
                if (start < g_slots)
                {
                    const uint32_t scroll = start < 20u ? 0u : std::min(start - 2u, g_slots - kWindow);
                    write32(fe + 0x74u, start - scroll);
                    write32(fe + 0x78u, scroll);
                    if (vendetta_mods::detailLog())
                        std::cerr << "[wrestlers] player " << read32(fe + 0x1Cu) + 1u << "'s cursor starts on slot " << start + 1u
                                  << std::endl;
                }
            }
            returnToCaller(ctx);
        }

        // The openers' stores (each hook makes the store its jal replaced, then returns after the jal's delay slot)
        void openScroll(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            write32(getRegU32(ctx, 18) + 0x78u, 0u);
            g_opened = true;
            returnToCaller(ctx);
        }
        void openCursor(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            write32(getRegU32(ctx, 17) + 0x74u, getRegU32(ctx, 4));
            g_opened = true;
            returnToCaller(ctx);
        }
        void openTeams(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            write32(getRegU32(ctx, 19) + 0x74u, getRegU32(ctx, 4));
            g_opened = true;
            returnToCaller(ctx);
        }

        void canUp(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t slot = getRegU32(ctx, 5);
            setReturnU32(ctx, (slot & 1u) && pickable(getRegU32(ctx, 4), slot - 1u) ? 1u : 0u);
            returnToCaller(ctx);
        }

        void canDown(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t slot = getRegU32(ctx, 5);
            setReturnU32(ctx, !(slot & 1u) && pickable(getRegU32(ctx, 4), slot + 1u) ? 1u : 0u);
            returnToCaller(ctx);
        }

        void left(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t fe = getRegU32(ctx, 4);
            const int32_t slot = static_cast<int32_t>(getRegU32(ctx, 5));
            int32_t columns = 0;
            for (int32_t s = slot - 2; s >= 0; s -= 2)
                if (pickable(fe, static_cast<uint32_t>(s)))
                {
                    columns = (slot - s) / 2;
                    break;
                }
            setReturnU32(ctx, static_cast<uint32_t>(columns));
            returnToCaller(ctx);
        }

        void right(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t fe = getRegU32(ctx, 4);
            const int32_t slot = static_cast<int32_t>(getRegU32(ctx, 5));
            int32_t columns = 0;
            for (int32_t s = slot + 2; s < static_cast<int32_t>(g_slots); s += 2)
                if (pickable(fe, static_cast<uint32_t>(s)))
                {
                    columns = (s - slot) / 2;
                    break;
                }
            setReturnU32(ctx, static_cast<uint32_t>(columns));
            returnToCaller(ctx);
        }

        void anyBefore(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t fe = getRegU32(ctx, 4);
            uint32_t found = 0;
            for (int32_t s = static_cast<int32_t>(getRegU32(ctx, 5)) - 1; s >= 0 && !found; --s)
                found = pickable(fe, static_cast<uint32_t>(s)) ? 1u : 0u;
            setReturnU32(ctx, found);
            returnToCaller(ctx);
        }

        void anyAfter(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t fe = getRegU32(ctx, 4);
            uint32_t found = 0;
            for (uint32_t s = getRegU32(ctx, 5) + kWindow; s < g_slots && !found; ++s)
                found = pickable(fe, s) ? 1u : 0u;
            setReturnU32(ctx, found);
            returnToCaller(ctx);
        }

        const AttirePictures *picturesOf(uint32_t number)
        {
            return number >= kPictureBase && number - kPictureBase < g_attirePictures.size()
                       ? &g_attirePictures[number - kPictureBase]
                       : nullptr;
        }

        // FUN_0017c2c0(index): new attires have indexes from 60 (past the game's 60-entry logo table): their own
        // logo's number when they have one, else none.
        void logo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            uint32_t index = getRegU32(ctx, 4);
            bool byRecord = getRegU32(ctx, 31) == kLogoByRecordCall;
            if (byRecord && index >= kFirstNewRecord && index < g_endRecord)
            {
                // a record of ours: by its unlock index (a new attire's own; a moved slot's record's: the game's, or an
                // added attire's own; one of the recomp's own attires a mod gave pictures: that set's)
                index = read32(vendetta_store::kCharacterTable + kRecordSize * index + 0x18u);
                byRecord = false;
            }
            if (!byRecord && index >= kFirstLogoIndex && index < kFirstLogoIndex + g_attirePictures.size())
            {
                const uint32_t attire = index - kFirstLogoIndex;
                const AttirePictures &pictures = g_attirePictures[attire];
                const bool own = pictures.logo && vendetta_pictures::available();
                setReturnU32(ctx, own ? kPictureBase + attire : pictures.gameLogo >= 0 ? static_cast<uint32_t>(pictures.gameLogo) : kNoLogo);
                returnToCaller(ctx);
                return;
            }
            // a replaced attire (by record, or by its unlock index): its own logo, a game wrestler's named, none for a
            // new identity without one, else the game's
            const Replaced *rep = nullptr;
            if (byRecord)
            {
                if (const auto found = g_replaced.find(index); found != g_replaced.end())
                    rep = &found->second;
            }
            else
                for (const auto &[record, replaced] : g_replaced)
                    if (replaced.unlockIndex == index)
                        rep = &replaced;
            if (rep)
            {
                const bool own = rep->pictures != ~0u && g_attirePictures[rep->pictures].logo && vendetta_pictures::available();
                const int32_t named = rep->pictures != ~0u ? g_attirePictures[rep->pictures].gameLogo : -1;
                if (own || named >= 0 || rep->noLogo)
                {
                    setReturnU32(ctx, own ? kPictureBase + rep->pictures : named >= 0 ? static_cast<uint32_t>(named) : kNoLogo);
                    returnToCaller(ctx);
                    return;
                }
            }
            g_originalLogo(rdram, ctx, runtime);
        }

        // The pictures of the wrestlers from `from - kWantBehind` to `from + kWantAhead` in grid order, read ahead.
        void wantAround(int from)
        {
            for (int w = std::max(0, from - kWantBehind);
                 w <= std::min(static_cast<int>(g_firstAttires.size()) - 1, from + kWantAhead); ++w)
            {
                const AttirePictures &q = g_attirePictures[g_firstAttires[w]];
                for (uint32_t id : {q.render, q.icon, q.shade, q.logo})
                    if (id)
                        vendetta_pictures::want(id);
            }
        }

        // FUN_00184d78(context, group, n): a new attire's picture is drawn from its file over a stand-in the game
        // uploads (or, when the file can't be shown, the "based on" attire's own picture). Showing any of an
        // attire's pictures reads its others in the background, so they are ready when the cursor reaches it.
        void findPicture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t group = getRegU32(ctx, 5), n = getRegU32(ctx, 6);
            const AttirePictures *p = picturesOf(group == 4u ? n >> 1 : n);
            if (p && (group == 3u || group == 4u || group == 6u))
            {
                uint32_t number = n;
                if (group == 6u)
                    number = p->render && vendetta_pictures::show(kRenderSlot, p->render) ? kStandInRender : p->gameRender;
                else if (group == 4u)
                {
                    const uint32_t id = (n & 1u) ? p->shade : p->icon;
                    number = (id && vendetta_pictures::show(kIconSlot, id) ? kStandInIcon : p->gameIcon) * 2u + (n & 1u);
                }
                else
                {
                    if (!(p->logo && vendetta_pictures::show(kLogoSlot, p->logo)))
                        vendetta_pictures::hide(kLogoSlot); // asked for after its file failed: shown as nothing
                    number = kStandInLogo;
                }
                for (uint32_t id : {p->render, p->icon, p->shade, p->logo})
                    if (id)
                        vendetta_pictures::want(id);
                if (group == 4u)
                {
                    // a grid tile: the wrestlers around it in the grid too, so the cursor never meets an unread picture
                    const uint32_t attire = (n >> 1) - kPictureBase;
                    const auto here = std::find(g_firstAttires.begin(), g_firstAttires.end(), attire);
                    if (here != g_firstAttires.end())
                        wantAround(static_cast<int>(here - g_firstAttires.begin()));
                }
                SET_GPR_U32(ctx, 6, number);
            }
            g_originalFindPicture(rdram, ctx, runtime);
        }

        // A story hero's attire replaced with fight values or moves of its own (the hero rules below are skipped for it;
        // one that brings only names, pictures or a model keeps them, as the game's)
        bool ownHeroData(uint32_t record)
        {
            const auto rep = g_replaced.find(record);
            return record < 12u && rep != g_replaced.end() && (rep->second.wpar || rep->second.wwaz);
        }

        // FUN_0013e958(fighter): a story hero (records 0 to 11) fights with the moves and fight values of the build his
        // stats reach, whatever attire he wears; a replaced hero attire with its own fights with its own
        void heroBuild(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t fighter = getRegU32(ctx, 4);
            const uint32_t record = read32(fighter + 0x34u);
            if (ownHeroData(record))
            {
                write32(fighter + 0x38u, record);
                returnToCaller(ctx);
                return;
            }
            g_originalHeroBuild(rdram, ctx, runtime);
        }

        // ... and no profile upgrades for a replaced hero attire (the player's attire: the front end's +0x44[p], p from
        // the block written)
        void heroUpgrades(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t out = getRegU32(ctx, 4), base = getRegU32(ctx, 6);
            const uint32_t player = (out - kHeroBonus) / 0x18u;
            const bool known = out >= kHeroBonus && (out - kHeroBonus) % 0x18u == 0u && player < 4u;
            const uint32_t record = known ? base + read32(kFrontEnd + 0x44u + 4u * player) : ~0u;
            if (std::getenv("VENDETTA_WRESTLERLOG"))
                std::cerr << "[wrestlers] hero upgrades: out 0x" << std::hex << out << std::dec << " base " << base
                          << (known ? " player " + std::to_string(player) + " record " + std::to_string(record) : std::string(" (not a player's block)"))
                          << (known && ownHeroData(record) ? ": a replaced attire with its own fight values, none added" : "")
                          << std::endl;
            if (known && ownHeroData(record))
            {
                for (uint32_t k = 0; k < 6u; ++k)
                    write32(out + 4u * k, 0u);
                returnToCaller(ctx);
                return;
            }
            g_originalHeroUpgrades(rdram, ctx, runtime);
        }

        // FUN_00151808(record): a moved slot's base (a new record) asks for its game record, so a locked artist given
        // added attires keeps his red silhouette on Choose Fighter
        void isArtist(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t record = getRegU32(ctx, 4);
            for (const Moved &m : g_moved)
                if (m.first == record)
                    SET_GPR_U32(ctx, 4, m.base);
            g_originalIsArtist(rdram, ctx, runtime);
        }

        void loadMatch(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            completeMoveData(getRegU32(ctx, 31));
            g_originalLoadMatch(rdram, ctx, runtime);
        }

        // A match with a mod's own voice in it: each fighter's voice row as the game's sound setup will read it (the
        // moved voice table), one line.
        void logVoices()
        {
            std::string line;
            bool own = false;
            for (uint32_t p = 0; p < 4u; ++p)
            {
                const int32_t record = static_cast<int32_t>(read32(0x236208u + 4u * p));
                if (record < 0)
                    continue;
                const uint32_t row = read32(vendetta_store::kVoiceMap + 4u * static_cast<uint32_t>(record));
                own = own || row >= kGameVoiceRows;
                const uint32_t at = vendetta_store::kVoiceTable + kVoiceRowSize * row;
                const auto name = [&](uint32_t field)
                {
                    std::string s(reinterpret_cast<const char *>(guest(at + field)), 10u);
                    return s.substr(0, s.find('\0'));
                };
                const uint32_t grunt = read32(at + 0x14u);
                line += (line.empty() ? "" : ", ") + guestString(read32(vendetta_store::kCharacterTable + kRecordSize * static_cast<uint32_t>(record) + 4u)) +
                        " row " + std::to_string(row) + " (intro " + name(0x20u) + ", win " + name(0x2Au) + ", grunts " +
                        (grunt >= 1u && grunt <= 9u ? kGrunts[grunt - 1u] : "?") + (read32(at + 0x10u) ? ", man)" : ", woman)");
            }
            if (own)
                std::cerr << "[wrestlers] the match's voices: " << line << std::endl;
        }

        void matchInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            completeMoveData(getRegU32(ctx, 31));
            logVoices();
            g_originalMatchInit(rdram, ctx, runtime);
        }

        float readFloat(uint32_t address)
        {
            float value = 0.0f;
            std::memcpy(&value, g_rdram + (address & PS2_RAM_MASK), 4);
            return value;
        }
        void writeFloat(uint32_t address, float value) { std::memcpy(g_rdram + (address & PS2_RAM_MASK), &value, 4); }

        // FUN_001588c0: the font's glyph for a character (A-Z, then ' . ! & -), -1 for any other
        int glyph(char c)
        {
            if (c >= 'A' && c <= 'Z')
                return c - 'A';
            switch (c)
            {
            case '\'': return 26;
            case '.': return 27;
            case '!': return 28;
            case '&': return 29;
            case '-': return 30;
            default: return -1;
            }
        }

        // FUN_001586c0's width of a text at x scale 1
        float naturalWidth(uint32_t object, uint32_t text)
        {
            float width = 0.0f;
            for (uint32_t i = 0; i < 512u; ++i)
            {
                const char c = static_cast<char>(g_rdram[(text + i) & PS2_RAM_MASK]);
                if (!c)
                    break;
                const int g = glyph(c);
                width += g < 0 ? readFloat(object + 8u) : readFloat(kGlyphs + 16u * g + 8u) - readFloat(kGlyphs + 16u * g);
                width += readFloat(object + 0xCu);
            }
            return width;
        }

        bool isOneOf(uint32_t ra, const uint32_t (&list)[3]) { return ra == list[0] || ra == list[1] || ra == list[2]; }

        // A winner banner line too wide for the screen: the object shrunk before it is measured, so the banner centres
        // the smaller width itself (every phase alike, the zoom in and out included)
        void textMeasure(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_bannerShrink = 1.0f;
            if (isOneOf(getRegU32(ctx, 31), kBannerMeasured))
            {
                const uint32_t object = getRegU32(ctx, 4);
                const float width = naturalWidth(object, getRegU32(ctx, 5));
                if (width > kBannerWidth)
                {
                    g_bannerShrink = kBannerWidth / width;
                    g_bannerScaleY = readFloat(object + 4u);
                    for (uint32_t field : {0x0u, 0x4u, 0xCu})
                        writeFloat(object + field, readFloat(object + field) * g_bannerShrink);
                }
            }
            g_originalTextMeasure(rdram, ctx, runtime);
        }

        // ... and drawn lower by what it lost, so its middle stays where the banner put it
        void textDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_bannerShrink < 1.0f && isOneOf(getRegU32(ctx, 31), kBannerDrawn))
                ctx->f[13] += kBannerHalfHeight * g_bannerScaleY * (1.0f - g_bannerShrink);
            g_bannerShrink = 1.0f;
            g_originalTextDraw(rdram, ctx, runtime);
        }
    }

    uint32_t endRecord() { return g_endRecord; }

    const std::vector<SlotFile> &slotFiles() { return g_slotFiles; }

    const Movement *movement(uint32_t record)
    {
        const auto found = g_movement.find(record);
        return found == g_movement.end() ? nullptr : &found->second;
    }

    const std::vector<MovementRow> &movementRows()
    {
        static const std::vector<MovementRow> rows = {
            {"stance", 9, {}}, {"walking", 9, {}}, {"run", 3, {}}, {"block", 5, {}}, {"dodge", 5, {}}, {"pin", 2, {}},
            {"ring out: through the ropes", -1, {"normal", "athletic", "heavy", "woman"}},
            {"ring out: down to the floor", -1, {"normal", "athletic", "heavy", "woman"}},
            {"ring in: climb up from the floor", -1, {"normal", "woman"}},
            {"ring in: over the ropes", -1, {"normal", "heavy", "woman"}},
            {"ring in: from the apron", -1, {"normal", "athletic A", "athletic B", "athletic C", "heavy", "woman"}}};
        return rows;
    }

    std::string gameFullName(uint32_t record) { return record < g_gameNames.size() ? g_gameNames[record].first : std::string(); }

    uint32_t choiceBase(uint32_t record)
    {
        for (const Moved &m : g_moved)
            if (m.base == record)
                return m.first;
        return record;
    }

    std::vector<uint32_t> recordsNamed(const std::string &name)
    {
        const std::string want = upper(name);
        std::vector<uint32_t> records;
        for (uint32_t record = 0; record < g_gameNames.size(); ++record)
            if (g_gameNames[record].first == want || g_gameNames[record].second == want)
                records.push_back(record);
        for (const Wrestler &w : g_wrestlers)
            if (w.names.count(want))
                records.insert(records.end(), w.records.begin(), w.records.end());
        for (const auto &[record, rep] : g_replaced)
            if (rep.names.count(want) && std::find(records.begin(), records.end(), record) == records.end())
                records.push_back(record);
        for (const Moved &m : g_moved)
            if (std::any_of(records.begin(), records.end(), [&](uint32_t r) { return r >= m.base && r < m.base + m.gameCount; }))
                for (uint32_t k = 0; k < m.count; ++k)
                    if (std::find(records.begin(), records.end(), m.first + k) == records.end())
                        records.push_back(m.first + k);
        return records;
    }

    void install(PS2Runtime &runtime)
    {
        g_rdram = runtime.memory().getRDRAM();
        g_originalLogo = runtime.lookupFunction(kLogo);
        g_originalLoadMatch = runtime.lookupFunction(kLoadMatch);
        g_originalMatchInit = runtime.lookupFunction(kMatchInit);
        g_originalFindPicture = runtime.lookupFunction(kFindPicture);
        g_originalTextMeasure = runtime.lookupFunction(kTextMeasure);
        g_originalTextDraw = runtime.lookupFunction(kTextDraw);
        if (!g_originalLogo || !g_originalLoadMatch || !g_originalMatchInit || !g_originalFindPicture ||
            !g_originalTextMeasure || !g_originalTextDraw)
        {
            vendetta_mods::problem() << "[wrestlers] the game's routines were not found" << std::endl;
            return;
        }
        // the copies are read by the patched game code whether or not a mod adds a wrestler
        buildTables();
        runtime.replaceFunction(kRecount, recount);
        runtime.registerFunction(kHookOpenScroll, openScroll);
        runtime.registerFunction(kHookOpenCursor, openCursor);
        runtime.registerFunction(kHookOpenTeams, openTeams);
        runtime.replaceFunction(kCanUp, canUp);
        runtime.replaceFunction(kCanDown, canDown);
        runtime.replaceFunction(kLeft, left);
        runtime.replaceFunction(kRight, right);
        runtime.replaceFunction(kAnyBefore, anyBefore);
        runtime.replaceFunction(kAnyAfter, anyAfter);
        runtime.replaceFunction(kLogo, logo);
        if (!g_attirePictures.empty())
        {
            runtime.replaceFunction(kFindPicture, findPicture);
            // the first new wrestlers are reached straight from the game's own: read theirs from the start
            wantAround(0);
        }
        g_originalHeroBuild = runtime.lookupFunction(kHeroBuild);
        g_originalHeroUpgrades = runtime.lookupFunction(kHeroUpgrades);
        if (g_originalHeroBuild && g_originalHeroUpgrades &&
            std::any_of(g_replaced.begin(), g_replaced.end(), [](const auto &r) { return ownHeroData(r.first); }))
        {
            runtime.replaceFunction(kHeroBuild, heroBuild);
            runtime.replaceFunction(kHeroUpgrades, heroUpgrades);
        }
        g_originalIsArtist = runtime.lookupFunction(kIsArtist);
        if (g_originalIsArtist && !g_moved.empty())
            runtime.replaceFunction(kIsArtist, isArtist);
        runtime.replaceFunction(kLoadMatch, loadMatch);
        runtime.replaceFunction(kMatchInit, matchInit);
        runtime.replaceFunction(kTextMeasure, textMeasure);
        runtime.replaceFunction(kTextDraw, textDraw);
    }

    const ModelFile *modelFile(uint32_t record)
    {
        if (const auto rep = g_replaced.find(record); rep != g_replaced.end())
        {
            if (!rep->second.model.model.empty())
                return &rep->second.model;
            if (rep->second.gameModel || !ownWrestler(record))
                return nullptr; // (one of the recomp's own attires replaced without a model: its own model file stays)
        }
        if (record < kFirstNewRecord || record - kFirstNewRecord >= g_modelFiles.size())
            return nullptr;
        const ModelFile &model = g_modelFiles[record - kFirstNewRecord];
        return model.model.empty() ? nullptr : &model;
    }
}

void installVendettaWrestlers(PS2Runtime &runtime) { vendetta_wrestlers::install(runtime); }
