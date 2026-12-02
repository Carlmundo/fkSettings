#include <cstdio>
#include <cstdlib>
#include <vector>
#include <stdexcept>
#include "../fkSettings/SecretWeapons.cpp"
#include "../fkSettings/FrontendNetwork.cpp"
namespace FN = FrontendNetwork;

namespace SW = SecretWeapons;
static std::vector<std::string> nativeResourcePaths;

static void Check(bool value, const char* description)
{
    if (!value) throw std::runtime_error(description);
}

static void LanguageTests()
{
    const std::array<const wchar_t*, 8> english{
        L"Salvation Army", L"MB Bomb", L"Sheep Strike", L"Carpet Bomb",
        L"Cloned Sheep", L"Concrete Donkey", L"Nuclear Bomb", L"Magic Bullet" };
    for (const char* language : { "en", "", "unknown", "\xEF\xBB\xBF" "en\r\n" })
    {
        SW::SetLanguage(language);
        for (size_t i = 0; i < english.size(); ++i)
            Check(*SW::Weapons[i].name == english[i], "English and fallback preserve names");
    }
    const std::array<const wchar_t*, 8> chinese{
        L"\u6551\u4e16\u519b", L"MB\u70b8\u5f39", L"\u7ef5\u7f8a\u7a7a\u88ad", L"\u5730\u6bef\u5f0f\u8f70\u70b8",
        L"\u514b\u9686\u7ef5\u7f8a", L"\u6df7\u51dd\u571f\u5927\u7b28\u9a74", L"\u6838\u5f39", L"\u9b54\u672f\u5b50\u5f39" };
    for (const char* language : { "zh-Hans", "\xEF\xBB\xBF" "zh-Hans\r\n" })
    {
        SW::SetLanguage(language);
        for (size_t i = 0; i < chinese.size(); ++i)
            Check(*SW::Weapons[i].name == chinese[i], "Chinese translations preserve all eight weapon names");
    }
    struct Translation { const char* code; const wchar_t* salvationArmy; const wchar_t* magicBullet; };
    const Translation translations[] = {
        { "cs", L"Arm\u00e1da sp\u00e1sy", L"Magick\u00e1 kulka" },
        { "de", L"Heilsarmee", L"Zauberkugel" },
        { "es", L"Ej\u00e9rcito de Salvaci\u00f3n", L"Bala M\u00e1gica" },
        { "es-419", L"Ej\u00e9rcito Salva", L"Bala m\u00e1gica" },
        { "fr", L"Arm\u00e9e du salut", L"Balle magique" },
        { "is", L"Hj\u00e1lpr\u00e6\u00f0isherinn", L"T\u00f6frak\u00fala" },
        { "it", L"Esercito della salvezza", L"Pallottola magica" },
        { "nl", L"Leger des Twijfels", L"Tover Kogel" },
        { "pl", L"Armia Zbawienia", L"Magiczny pocisk" },
        { "pt", L"Ex\u00e9rcito de Resgate", L"Bala M\u00e1gica" },
        { "pt-br", L"Ex\u00e9rcito da Salva\u00e7\u00e3o", L"Bala M\u00e1gica" },
        { "ru", L"\u0410\u0440\u043c\u0438\u044f \u0441\u043f\u0430\u0441\u0435\u043d\u0438\u044f",
            L"\u0412\u043e\u043b\u0448\u0435\u0431\u043d\u0430\u044f \u043f\u0443\u043b\u044f" },
        { "sv", L"Fr\u00e4lsningsarm\u00e9n", L"Magisk Kula" },
    };
    for (const auto& translation : translations)
    {
        SW::SetLanguage(translation.code);
        Check(SW::strings.strSalvationArmy == translation.salvationArmy &&
            SW::strings.strMagicBullet == translation.magicBullet,
            "native menu translations match current names and preserve Unicode");
        for (const auto& weapon : SW::Weapons)
            Check(!weapon.name->empty(), "all eight translated weapon captions are populated");
    }
    SW::SetLanguage(" \tpt\r\n");
    Check(SW::strings.strSheepStrike == L"Ataque Ovelhas", "whitespace selects Portuguese translations");
    SW::SetLanguage("\xEF\xBB\xBF" "fr\r\n");
    Check(SW::strings.strClonedSheep == L"Mouton clon\u00e9", "BOM selects accented French translation");
    SW::SetLanguage("en");
    puts("PASS: native secret weapon translations, Unicode, Chinese names, English fallback and BOM/whitespace handling");
}

static size_t __cdecl TestRead(void* buffer, size_t size, size_t count, void* stream)
{
    return fread(buffer, size, count, static_cast<FILE*>(stream));
}

static size_t __cdecl TestWrite(const void* buffer, size_t size, size_t count, void* stream)
{
    return fwrite(buffer, size, count, static_cast<FILE*>(stream));
}

static void SchemeTests()
{
    auto payload = SW::image + 0x187648;
    for (size_t i = 0; i < SW::NativeSchemePayloadSize; ++i)
        payload[i] = static_cast<BYTE>(i);
    const std::vector<BYTE> expected(payload, payload + SW::NativeSchemePayloadSize);
    SW::originalRead = TestRead;
    SW::originalWrite = TestWrite;
    for (int stock : { 0, 1, 9, 10, 11, 98, 99 })
    {
        FILE* stream = nullptr;
        Check(fopen_s(&stream, "Release/secret-weapons-test.wep", "w+b") == 0, "open scheme fixture");
        BYTE header[24]{};
        fwrite(header, 1, sizeof(header), stream);
        for (size_t i = 0; i < SW::Weapons.size(); ++i)
            SW::secretStocks[i] = (stock + i) % 100;
        const auto stocks = SW::secretStocks;
        Check(SW::WriteFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, stream) == 38, "save payload");
        Check(ftell(stream) == 0x1532, "extension file length");
        fflush(stream);
        fseek(stream, 0x14e0, SEEK_SET);
        std::array<BYTE, 82> trailer{};
        Check(fread(trailer.data(), 1, trailer.size(), stream) == trailer.size(), "read saved trailer");
        Check(memcmp(trailer.data(), "PLUS", 4) == 0, "PLUS signature at native payload end");
        const size_t groupOffsets[]{0,13,22,31,40,50,59,66};
        for (size_t i = 0; i < stocks.size(); ++i)
        {
            const size_t offset = 4 + groupOffsets[i];
            Check(trailer[offset] == stocks[i],"each weapon group starts with one stock byte");
            const size_t propertyOffset=SW::Settings::Weapons[i].offset;
            const size_t end=i+1<stocks.size() ? SW::Settings::Weapons[i+1].offset : SW::Settings::ByteCount;
            Check(!memcmp(trailer.data()+offset+1,SW::secretProperties.data()+propertyOffset,end-propertyOffset),
                "each weapon's properties immediately follow its one-byte stock in frontend order");
        }
        fseek(stream, 24, SEEK_SET);
        SW::secretStocks.fill(8);
        Check(SW::ReadFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, stream) == 38, "load payload");
        Check(SW::secretStocks == stocks, "round trip all eight independent stocks");
        Check(memcmp(payload, expected.data(), expected.size()) == 0, "native records unchanged");
        fclose(stream);
    }
    for (int malformed : { 0, 1, 2, 3, 4, 5 })
    {
        FILE* stream = nullptr;
        Check(fopen_s(&stream, "Release/secret-weapons-test.wep", "w+b") == 0, "open legacy fixture");
        fwrite(expected.data(), 1, expected.size() - (malformed == 5 ? 1 : 0), stream);
        SW::SchemeExtension extension{};
        std::array<uint32_t,8> savedStocks{}; savedStocks.fill(7);
        extension.values=SW::EncodeSchemeValues(savedStocks,SW::Settings::Defaults());
        if (malformed == 1) extension.magic[0] = 'X';
        if (malformed == 2) extension.values.front() = 100;
        if (malformed == 3) extension.values[66] = 100;
        if (malformed >= 1 && malformed <= 4)
            fwrite(&extension, 1, malformed == 4 ? 8 : sizeof(extension), stream);
        fflush(stream);
        rewind(stream);
        SW::secretStocks.fill(9);
        SW::ReadFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, stream);
        decltype(SW::secretStocks) expectedStocks{};
        if(malformed==2 || malformed==3)
        {
            expectedStocks.fill(7);
            expectedStocks[malformed==2 ? 0 : 7]=0;
        }
        if(malformed==4) expectedStocks[0]=7;
        Check(SW::secretStocks==expectedStocks,"missing or invalid stock bytes default without discarding valid stocks");
        fclose(stream);
    }
    FILE* stream = nullptr;
    Check(fopen_s(&stream, "Release/secret-weapons-test.wep", "w+b") == 0, "open unrelated fixture");
    SW::WriteFile(expected.data(), 1, expected.size(), stream);
    Check(ftell(stream) == static_cast<long>(expected.size()), "unrelated write has no extension");
    fclose(stream);
}

static std::vector<BYTE> sentPacket;
static void* sentObject = nullptr;
static uint32_t sentSession = 0, sentPlayer = 0;
static void __fastcall CaptureSend(void* object, void*, uint32_t session, uint32_t player,
    const void* packet, uint32_t length)
{
    sentObject = object;
    sentSession = session;
    sentPlayer = player;
    sentPacket.assign(static_cast<const BYTE*>(packet), static_cast<const BYTE*>(packet) + length);
}

static void __fastcall CaptureBroadcast(void* object, void*, uint32_t session, const void* packet, uint32_t length)
{
    CaptureSend(object, nullptr, session, 0xffffffff, packet, length);
}

static int receiveCalls = 0;
static uint32_t receivedLength = 0, receivedSender = 0;
static const void* receivedPointer = nullptr;
static decltype(SW::secretStocks) stocksDuringReceive{};
static void __fastcall CaptureReceive(void*, void*, uint32_t sender, const void* packet, uint32_t length)
{
    ++receiveCalls;
    receivedSender = sender;
    receivedLength = length;
    receivedPointer = packet;
    stocksDuringReceive = SW::secretStocks;
}

static bool cheat = false;
static void __fastcall NativePrepare(void* object, void*, int mode)
{
    if (mode == 0 || mode == -23)
        for (int team = 0; team < 6; ++team)
            memset(static_cast<BYTE*>(object) + 0x497 + team * 0x108, cheat ? 0xff : 0, 49);
}

static void NetworkTests()
{
    FN::originalSendToPlayer = reinterpret_cast<FN::SendToPlayer>(CaptureSend);
    FN::originalSendToAll = reinterpret_cast<FN::SendToAll>(CaptureBroadcast);
    FN::originalReceivePacket = reinterpret_cast<FN::ReceivePacket>(CaptureReceive);
    SW::originalPrepareStocks = reinterpret_cast<SW::PrepareStocks>(NativePrepare);
    std::vector<BYTE> lobby(0x1640);
    constexpr uint32_t host = 1234;
    *reinterpret_cast<uint32_t*>(lobby.data() + 0x163c) = host;
    std::array<BYTE, SW::NativeWeaponPacketSize> native{};
    for (size_t i = 4; i < native.size(); ++i) native[i] = static_cast<BYTE>(i);
    const uint32_t type = SW::WeaponSchemePacketType;
    memcpy(native.data(), &type, sizeof(type));
    for (uint32_t reliable : { 0u, 1u })
    {
        *reinterpret_cast<uint32_t*>(SW::image + 0x188b14) = reliable;
        for (int broadcast : { 0, 1 })
        {
            for (int stock : { 0, 1, 9, 10, 11, 98, 99 })
            {
                for (size_t i = 0; i < SW::Weapons.size(); ++i)
                    SW::secretStocks[i] = (stock + i) % 100;
                const auto hostStocks = SW::secretStocks;
                if (broadcast)
                    FN::SendPacketToAll(lobby.data(), nullptr, host, native.data(), native.size());
                else
                    FN::SendPacketToPlayer(lobby.data(), nullptr, host, 9876, native.data(), native.size());
                Check(sentObject == lobby.data() && sentSession == host &&
                    sentPlayer == (broadcast ? 0xffffffff : 9876), "preserve transport object, session and join target");
                Check(sentPacket.size() == SW::NetworkPacket{}.size() && memcmp(sentPacket.data(), native.data(), native.size()) == 0,
                    "append extension without altering 1600-byte normal weapon packet");
                Check(memcmp(sentPacket.data() + 0x640, "PLUS", 4) == 0, "network extension has PLUS and no version");
                SW::secretStocks.fill(5); // A client's unrelated local scheme.
                FN::ReceiveLobbyPacket(lobby.data(), nullptr, host, sentPacket.data(),
                    static_cast<uint32_t>(sentPacket.size()) + reliable * 4);
                Check(SW::secretStocks == hostStocks && stocksDuringReceive == hostStocks,
                    "host stocks replace client scheme before native weapon processing");
                Check(receivedLength == native.size() && receivedSender == host && receivedPointer == sentPacket.data(),
                    "native decoder receives its unchanged original payload");
                std::vector<BYTE> game(0xcf0, 0);
                SW::PrepareWeaponStocks(game.data(), nullptr, 0);
                for (int team = 0; team < 6; ++team)
                    for (size_t i = 0; i < SW::Weapons.size(); ++i)
                        Check(game[SW::GameObjectHeaderSize + SW::Weapons[i].stockOffset + team * SW::TeamStride] ==
                            (hostStocks[i] == 10 ? 0xff : hostStocks[i]), "client game.dat stock matches host for every team");
            }
        }
        for (int malformed : { 0, 1, 2, 3, 4, 5 })
        {
            SW::secretStocks.fill(0); // Default must clear clients too.
            FN::SendPacketToAll(lobby.data(), nullptr, host, native.data(), native.size());
            if (malformed == 1) sentPacket.resize(native.size()); // Unmodified host.
            if (malformed == 2) sentPacket[native.size() + 4 + 7 * sizeof(uint32_t)] = 100; // Last stock DWORD > 99.
            if (malformed == 3) sentPacket[native.size()] = 'X';
            if (malformed == 4) sentPacket.resize(sentPacket.size() - 4);
            if (malformed == 5) sentPacket.push_back(0);
            SW::secretStocks.fill(9);
            FN::ReceiveLobbyPacket(lobby.data(), nullptr, host, sentPacket.data(),
                static_cast<uint32_t>(sentPacket.size()) + reliable * 4);
            Check(SW::secretStocks == decltype(SW::secretStocks){}, "Default, legacy or invalid host extension clears stale stocks");
        }
        SW::secretStocks.fill(7);
        FN::ReceiveLobbyPacket(lobby.data(), nullptr, host + 1, sentPacket.data(),
            static_cast<uint32_t>(sentPacket.size()) + reliable * 4);
        Check(SW::secretStocks.front() == 7 && SW::secretStocks.back() == 7, "non-host packet cannot replace secret scheme");
        // Put a short trailer immediately before an inaccessible page. Reliable
        // receive's reported length includes a sequence DWORD before the pointer.
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        BYTE* guarded = static_cast<BYTE*>(VirtualAlloc(nullptr, info.dwPageSize * 2,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        Check(guarded != nullptr, "allocate packet boundary fixture");
        DWORD protect = 0;
        Check(VirtualProtect(guarded + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &protect) != FALSE,
            "guard packet boundary");
        for (size_t length : { native.size() - 1, native.size(), size_t(0x660), size_t(0x663) })
        {
            BYTE* packet = guarded + info.dwPageSize - length;
            memcpy(packet, native.data(), (std::min)(length, native.size()));
            if (length > native.size()) memset(packet + native.size(), 0, length - native.size());
            SW::secretStocks.fill(9);
            const int before = receiveCalls;
            FN::ReceiveLobbyPacket(lobby.data(), nullptr, host, packet, static_cast<uint32_t>(length) + reliable * 4);
            Check(receiveCalls == before + (length >= native.size() ? 1 : 0), "drop truncated native packet before decoder");
            Check(SW::secretStocks.front() == (length < native.size() ? 9u : 0u), "bounded trailer reads never cross receive buffer");
        }
        VirtualFree(guarded, 0, MEM_RELEASE);
    }
    *reinterpret_cast<uint32_t*>(SW::image + 0x188b14) = 0;
    const std::array<BYTE, 8> other{ 0x19, 0, 0, 0, 1, 2, 3, 4 };
    SW::secretStocks.fill(8);
    FN::SendPacketToAll(lobby.data(), nullptr, host, other.data(), other.size());
    Check(sentPacket == std::vector<BYTE>(other.begin(), other.end()), "unrelated outgoing packets unchanged");
    FN::ReceiveLobbyPacket(lobby.data(), nullptr, host, other.data(), other.size());
    Check(receivedLength == other.size() && receivedPointer == other.data() && SW::secretStocks.front() == 8,
        "unrelated incoming packets and stock state unchanged");
    puts("PASS: targeted/broadcast scheme transfer, both transport lengths, host authority, Default, malformed packets and all six client team stocks");
}

static void StockTests()
{
    constexpr std::array<size_t, 8> offsets{ 0x49e, 0x49f, 0x4a2, 0x4a3, 0x4a6, 0x4a7, 0x4aa, 0x4ab };
    for (size_t i = 0; i < offsets.size(); ++i)
        Check(SW::Weapons[i].stockOffset == offsets[i], "catalog matches supplied stock offsets");
    SW::originalPrepareStocks = reinterpret_cast<SW::PrepareStocks>(NativePrepare);
    for (int stock : { 0, 1, 9, 10, 11, 98, 99 })
    {
        std::vector<BYTE> object(0xcf0, 0x65);
        for (size_t i = 0; i < SW::Weapons.size(); ++i)
            SW::secretStocks[i] = (stock + i) % 100;
        SW::PrepareWeaponStocks(object.data(), nullptr, 0);
        for (size_t team = 0; team < 6; ++team)
        {
            for (size_t slot = 0x47b; slot < 0x47b + 49; ++slot)
            {
                BYTE expected = 0;
                for (size_t i = 0; i < SW::Weapons.size(); ++i)
                    if (slot == SW::Weapons[i].stockOffset)
                        expected = SW::secretStocks[i] == 10 ? 0xff : static_cast<BYTE>(SW::secretStocks[i]);
                Check(object[0x1c + slot + team * 0x108] == expected, "all secret team offsets and untouched native stock slots");
            }
            Check(object[0x1c + 0x47a + team * 0x108] == 0x65, "stock preparation does not touch preceding field");
        }
        SW::PrepareWeaponStocks(object.data(), nullptr, 1);
        for (size_t team = 0; team < 6; ++team)
            for (size_t i = 0; i < SW::Weapons.size(); ++i)
                Check(object[0x1c + SW::Weapons[i].stockOffset + team * 0x108] ==
                    (SW::secretStocks[i] == 10 ? 0xff : SW::secretStocks[i] * 2), "stock replenishment for every weapon and team");
        cheat = true;
        SW::secretStocks.fill(0);
        SW::PrepareWeaponStocks(object.data(), nullptr, -23);
        for (size_t team = 0; team < 6; ++team)
            for (const auto& weapon : SW::Weapons)
                Check(object[0x1c + weapon.stockOffset + team * 0x108] == 0xff, "all-weapons cheat preserved");
        cheat = false;
    }
}

static SW::Settings::Bytes PropertyPattern()
{
    auto bytes = SW::Settings::Defaults();
    for (const auto& weapon : SW::Settings::Weapons)
        for (size_t i = 0; i < weapon.count; ++i)
        {
            const auto property = weapon.properties[i];
            const int value = property == SW::Settings::Remembered ? 1 : property == SW::Settings::Retreat ? -1 :
                static_cast<int>(19 + weapon.offset + i) % (SW::Settings::Maximum(property) + 1);
            SW::Settings::Write(bytes, SW::Settings::FieldOffset(weapon, i), property,
                SW::Settings::Width(property) == 2 ? 1234 + int(i) : value);
        }
    return bytes;
}

static void PartialSchemeTests()
{
    namespace S=SW::Settings;
    auto payload=SW::image+0x187648;
    const std::vector<BYTE> native(payload,payload+SW::NativeSchemePayloadSize);
    const BYTE header[24]{};
    std::array<uint32_t,8> stocks{};
    for(size_t i=0;i<stocks.size();++i) stocks[i]=11+static_cast<uint32_t>(i);
    auto properties=PropertyPattern();
    S::Set(properties,7,S::HomingDelay,1234); S::Set(properties,7,S::HomingTime,8765);
    SW::SchemeExtension extension{};
    extension.values=SW::EncodeSchemeValues(stocks,properties);
    std::vector<BYTE> bytes(sizeof(extension)+3,0xA5);
    memcpy(bytes.data(),&extension,sizeof(extension));
    const auto defaults=S::Defaults();
    const size_t groupOffsets[]{0,13,22,31,40,50,59,66};
    for(size_t length=0;length<=bytes.size();++length)
    {
        FILE* file=nullptr;
        Check(tmpfile_s(&file)==0 && file,"open compact extension fixture");
        fwrite(header,1,sizeof(header),file); fwrite(native.data(),1,native.size(),file);
        fwrite(bytes.data(),1,length,file); fseek(file,sizeof(header),SEEK_SET);
        SW::secretStocks.fill(99); SW::secretProperties.fill(0xFF);
        Check(SW::ReadFile(payload,SW::WeaponRecordSize,SW::NativeWeaponCount,file)==SW::NativeWeaponCount,
            "compact extension preserves native read result");
        fclose(file);
        decltype(SW::secretStocks) expectedStocks{};
        auto expectedProperties=defaults;
        if(length==36)
        {
            // This exact total size is reserved for 1.7.1, even for a compact prefix.
            for(size_t i=0;i<stocks.size();++i)
            {
                uint32_t value=0;
                for(size_t b=0;b<4;++b) value|=uint32_t(bytes[4+i*4+b])<<(8*b);
                if(value<=99) expectedStocks[i]=value;
            }
        }
        else if(length>=4)
        {
            for(size_t i=0;i<stocks.size();++i)
            {
                const size_t stockOffset=4+groupOffsets[i];
                if(stockOffset<length && bytes[stockOffset]<=99) expectedStocks[i]=bytes[stockOffset];
                const size_t begin=S::Weapons[i].offset;
                const size_t end=i+1<stocks.size() ? S::Weapons[i+1].offset : S::ByteCount;
                for(size_t j=0;j<end-begin && stockOffset+1+j<length;++j)
                    expectedProperties[begin+j]=bytes[stockOffset+1+j];
            }
        }
        Check(SW::secretStocks==expectedStocks && SW::secretProperties==expectedProperties,
            "compact prefixes default missing bytes while reserving exact 1.7.1 size");
        Check(!memcmp(payload,native.data(),native.size()),"file decoding preserves native weapon bytes");
        if(length==0) Check(SW::secretProperties==defaults,"vanilla file uses native secret defaults");
        if(length==sizeof(extension)-1)
            Check(S::Get(SW::secretProperties,7,S::HomingTime)==9789 && SW::secretStocks==stocks,
                "compact partial homing word retains available byte and defaults missing byte");
    }
    SW::SchemeExtension171 legacy{{'P','L','U','S'},{{0,1,9,10,11,98,99,42}}};
    std::vector<BYTE> legacyBytes(sizeof(legacy)+1,0);
    memcpy(legacyBytes.data(),&legacy,sizeof(legacy));
    for(int extra : {-1,0,1})
    {
        FILE* file=nullptr; Check(tmpfile_s(&file)==0 && file,"open 1.7.1 size fixture");
        fwrite(header,1,sizeof(header),file); fwrite(native.data(),1,native.size(),file);
        fwrite(legacyBytes.data(),1,legacyBytes.size()-1+extra,file);
        Check(ftell(file)==0x1504+extra,"1.7.1 exact file-size boundary");
        fseek(file,sizeof(header),SEEK_SET);
        SW::secretStocks.fill(99); SW::secretProperties.fill(0xFF);
        SW::ReadFile(payload,SW::WeaponRecordSize,SW::NativeWeaponCount,file); fclose(file);
        if(extra==0)
        {
            Check(SW::secretStocks==legacy.stocks && SW::secretProperties==defaults,
                "exact 5380-byte 1.7.1 file loads eight DWORD stocks and defaults new properties");
            FILE* upgraded=nullptr; Check(tmpfile_s(&upgraded)==0 && upgraded,"open upgraded scheme fixture");
            fwrite(header,1,sizeof(header),upgraded);
            SW::WriteFile(payload,SW::WeaponRecordSize,SW::NativeWeaponCount,upgraded);
            Check(ftell(upgraded)==5426,"saving 1.7.1 scheme upgrades to current compact size");
            fseek(upgraded,sizeof(header),SEEK_SET);
            SW::secretStocks.fill(99); SW::secretProperties.fill(0xFF);
            SW::ReadFile(payload,SW::WeaponRecordSize,SW::NativeWeaponCount,upgraded); fclose(upgraded);
            Check(SW::secretStocks==legacy.stocks && SW::secretProperties==defaults,"1.7.1 to current round trip preserves stocks");
        }
        else Check(SW::secretStocks!=legacy.stocks,"1.7.1 decoder requires exactly 5380 bytes");
    }
    stocks[2]=100; S::Set(properties,0,S::Remembered,2); S::Set(properties,7,S::HomingDelay,10001);
    extension.values=SW::EncodeSchemeValues(stocks,properties);
    FILE* file=nullptr; Check(tmpfile_s(&file)==0 && file,"open invalid compact field fixture");
    fwrite(header,1,sizeof(header),file); fwrite(native.data(),1,native.size(),file);
    fwrite(&extension,1,sizeof(extension),file); fseek(file,sizeof(header),SEEK_SET);
    SW::ReadFile(payload,SW::WeaponRecordSize,SW::NativeWeaponCount,file); fclose(file);
    stocks[2]=0; S::Set(properties,0,S::Remembered,0); S::Set(properties,7,S::HomingDelay,100);
    Check(SW::secretStocks==stocks && SW::secretProperties==properties,"invalid compact fields default independently");
    puts("PASS: vanilla, exact 1.7.1 size, compact grouped stocks/properties, upgrade saves, short prefixes and future trailing bytes");
}

static void ReceiveProperties(void*, uint32_t, const void*, uint32_t) {}

static void PropertyTextTests(const char* path)
{
    HMODULE resources=LoadLibraryExA(path,nullptr,LOAD_LIBRARY_AS_DATAFILE);
    Check(resources!=nullptr,"load native value-format resources");
    const auto previous=SW::resourceModule;
    SW::resourceModule=resources;
    wchar_t actual[256]{},unit[128]{};
    for(int value : {0,1,75,255})
    {
        Check(LoadStringW(resources,value==1 ? 194 : 190,unit,128)!=0,"native Point/Points string exists");
        SW::PropertyText(SW::Settings::Damage,value,actual);
        Check(std::wstring(actual)==std::to_wstring(value)+L" "+unit,"damage uses native localized Point/Points suffix");
    }
    for(auto property : {SW::Settings::ClusterPower,SW::Settings::CrateWeight,SW::Settings::BlastPower,SW::Settings::ExplosionBias})
        for(int value : {0,1,100})
        {
            SW::PropertyText(property,value,actual);
            Check(std::wstring(actual)==std::to_wstring(value)+L" %","percentage uses native suffix and spacing");
        }
    for(auto property : {SW::Settings::Delay,SW::Settings::CrateAmmo,SW::Settings::Bomblets,SW::Settings::BombDamage,SW::Settings::ClusterCount,SW::Settings::ClusterDamage,SW::Settings::OverrideFuse})
    {
        SW::PropertyText(property,5,actual);
        Check(wcscmp(actual,L"5")==0,"plain native weapon values retain numeric formatting");
    }
    for(int value : {0,1,64,255})
    {
        Check(LoadStringW(resources,191,unit,128)!=0,"native Pixels string exists");
        SW::PropertyText(SW::Settings::LandSinkRate,value,actual);
        Check(std::wstring(actual)==std::to_wstring(value)+L" "+unit,"land sink rate uses native localized Pixels suffix");
    }
    for(int value : {0,60,255})
    {
        SW::PropertyText(SW::Settings::ClusterAngle,value,actual);
        Check(std::wstring(actual)==std::to_wstring(value)+L" \x00BA","cluster angle uses native angle suffix");
    }
    for(auto property : {SW::Settings::HomingDelay,SW::Settings::HomingTime})
        for(int value : {0,1,10,100,1000,1001,1234,9900,10000})
        {
            LoadStringW(resources,value==1000 ? 192 : 188,unit,128);
            SW::PropertyText(property,value,actual);
            const auto expected=std::to_wstring(value/1000)+L"."+(value%1000<10 ? L"0" : L"")+std::to_wstring(value%1000)+L" "+unit;
            Check(std::wstring(actual)==expected,"homing uses native millisecond formatting and localized Second/Seconds");
        }
    for(int value : {-1,0})
    {
        LoadStringW(resources,value<0 ? 4951 : 99,unit,128);
        SW::PropertyText(SW::Settings::Retreat,value,actual);
        Check(wcscmp(actual,unit)==0,"retreat uses native No retreat and Default captions");
    }
    SW::resourceModule=previous;
    FreeLibrary(resources);
    puts("PASS: native localized Point/Points, percentage suffixes, retreat endpoints and plain numeric values");
}

static void PropertyTests()
{
    namespace S = SW::Settings;
    const auto pattern = PropertyPattern();
    Check(S::Valid(pattern) && pattern.size() == 70 && S::FileSize == 101, "property ranges and exact grouped contract");
    const size_t offsets[]{0,12,20,28,36,45,53,59};
    for (size_t i=0; i<S::WeaponCount; ++i)
        Check(S::Weapons[i].offset == offsets[i], "independent weapon-group byte offsets");
    FILE* file=nullptr;
    Check(tmpfile_s(&file)==0 && file, "open property scheme fixture");
    SW::secretProperties=pattern;
    auto payload=SW::image+0x187648;
    SW::WriteFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, file);
    Check(ftell(file)==static_cast<long>(SW::NativeSchemePayloadSize+sizeof(SW::SchemeExtension)), "scheme carries every property byte");
    rewind(file);
    SW::secretProperties=S::Defaults();
    SW::ReadFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount,file);
    Check(SW::secretProperties==pattern,"all signed, byte and millisecond properties round trip through scheme");
    fclose(file);
    std::array<BYTE,SW::NativeWeaponPacketSize> native{}; native[0]=0x18;
    SW::NetworkPacket packet;
    Check(SW::ExtendNetworkPacket(native.data(),native.size(),packet),"build complete weapon packet");
    Check(!memcmp(packet.data()+SW::NativeWeaponPacketSize+36,pattern.data(),pattern.size()),"properties follow stock trailer in weapon order");
    SW::secretProperties=S::Defaults();
    SW::ReceiveWeaponNetworkPacket(nullptr,42,42,packet.data(),packet.size(),ReceiveProperties);
    Check(SW::secretProperties==pattern,"host property packet round trip");
    auto other=packet;
    other[SW::NativeWeaponPacketSize+36+2]=2; // Salvation Army Remembered.
    SW::ReceiveWeaponNetworkPacket(nullptr,43,42,other.data(),other.size(),ReceiveProperties);
    Check(SW::secretProperties==pattern,"non-host cannot overwrite weapon properties");
    SW::ReceiveWeaponNetworkPacket(nullptr,42,42,other.data(),other.size(),ReceiveProperties);
    Check(SW::secretProperties==S::Defaults(),"malformed property packet resets stale values");
    Check(S::Weapons[6].properties[S::Weapons[6].count-1]==S::LandSinkRate &&
        S::Minimum(S::LandSinkRate)==0 && S::Maximum(S::LandSinkRate)==255 && S::Default(47,S::LandSinkRate)==64,
        "Nuclear Bomb land sink rate is its last attribute with the full byte range and native default");
    Check(S::Maximum(S::Delay)==100 && S::Maximum(S::CrateAmmo)==100 && S::Maximum(S::CrateWeight)==100 &&
        S::Maximum(S::Retreat)==60 && S::Minimum(S::ExplosionBias)==0,"requested vanilla value limits");
    puts("PASS: all 70 property bytes, vanilla limits, per-weapon layout, scheme/network round trips and host authority");
}

static int nativeSelectCalls = 0;
static const BYTE* frontendFixture = nullptr;
static int nativeCommitCalls = 0;
static int nativeShowCalls = 0;
static void* expectedNativePage = nullptr;

static void __fastcall NativeCommit(void* page, void*)
{
    Check(page == expectedNativePage, "visibility handler commits the last valid native page");
    ++nativeCommitCalls;
}

static void __fastcall NativeShow(void*, void*, BOOL, UINT)
{
    ++nativeShowCalls;
}

static void ActivationTests(void* object, SW::Editor& editor, void* nativePage)
{
    if (!frontendFixture) return;
    // Run the supplied frontend's OnShowWindow implementation. Redirect only
    // its three callees and absolute dirty-flag address into the test fixture;
    // the handler's branches and native page-array access execute unchanged.
    constexpr size_t codeSize = 0x4c;
    BYTE* code = static_cast<BYTE*>(VirtualAlloc(nullptr, codeSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    Check(code != nullptr, "allocate visibility handler regression fixture");
    memcpy(code, frontendFixture + 0x8a139, codeSize);
    Check(code[0x0f] == 0xa0 && code[0x22] == 0xe8 && code[0x31] == 0xe8 && code[0x41] == 0xe8,
        "supplied frontend visibility handler matches fixture");
    *reinterpret_cast<BYTE**>(code + 0x10) = SW::image + 0x1b4e6c;
    auto redirect = [&](size_t offset, void* target)
    {
        *reinterpret_cast<uint32_t*>(code + offset + 1) =
            static_cast<uint32_t>(reinterpret_cast<uintptr_t>(target) - reinterpret_cast<uintptr_t>(code + offset + 5));
    };
    redirect(0x22, reinterpret_cast<void*>(SW::GetSelection));
    redirect(0x31, reinterpret_cast<void*>(NativeCommit));
    redirect(0x41, reinterpret_cast<void*>(NativeShow));
    DWORD oldProtect = 0;
    Check(VirtualProtect(code, codeSize, PAGE_EXECUTE_READ, &oldProtect) != FALSE, "protect regression code");
    FlushInstructionCache(GetCurrentProcess(), code, codeSize);
    using OnShow = void (__thiscall*)(void*, BOOL, UINT);
    const auto onShow = reinterpret_cast<OnShow>(code);
    expectedNativePage = nativePage;
    nativeCommitCalls = nativeShowCalls = 0;
    Check(SW::image[0x1b4e6c] == 0, "secret edits have no uncommitted native controls");
    for (int i = 0; i < 5; ++i)
    {
        onShow(object, FALSE, SW_OTHERZOOM);
        onShow(object, TRUE, SW_OTHERUNZOOM);
    }
    Check(nativeCommitCalls == 0 && nativeShowCalls == 10, "Alt+Tab preserves normal visibility handling without native commits");
    Check(SW::secretStocks[editor.secretIndex] == 7 && editor.secretSelected, "Alt+Tab preserves secret selection and stock");
    SW::image[0x1b4e6c] = 1;
    SendMessageW(editor.slider, TBM_SETPOS, TRUE, 8);
    SendMessageW(editor.panel, WM_HSCROLL, TB_THUMBPOSITION, reinterpret_cast<LPARAM>(editor.slider));
    Check(SW::image[0x1b4e6c] == 1, "secret edits preserve existing pending native edits");
    onShow(object, FALSE, SW_OTHERZOOM);
    onShow(object, TRUE, SW_OTHERUNZOOM);
    Check(nativeCommitCalls == 1 && nativeShowCalls == 12, "existing native edits still commit on deactivation");
    Check(SW::secretStocks[editor.secretIndex] == 8 && editor.secretSelected, "native commit leaves secret stock and selection intact");
    SW::image[0x1b4e6c] = 0;
    VirtualFree(code, 0, MEM_RELEASE);
    puts("PASS: repeated Alt+Tab visibility transitions execute the supplied native handler without committing a secret weapon as a native page");
}

static void __fastcall NativeSelect(void* object, void*)
{
    const auto window = SW::ObjectWindow(object);
    const int selection = static_cast<int>(SendMessageW(GetDlgItem(window, 2014), LB_GETCURSEL, 0, 0));
    auto editor = SW::GetEditor(window);
    auto safe = editor && SW::IsSecretSelection(selection) ? editor->nativeSelection : selection;
    Check(safe >= 0 && safe < 38, "native handler gets valid page index");
    *reinterpret_cast<int*>(static_cast<BYTE*>(object) + 0x9c) = safe;
    ++nativeSelectCalls;
}

static int __fastcall NativeSelection(void* object, void*)
{
    return static_cast<int>(SendMessageW(SW::ObjectWindow(object), LB_GETCURSEL, 0, 0));
}

static int nameLoadCalls = 0;
static BOOL __fastcall NativeLoadString(void* object, void*, UINT stringId)
{
    Check(object == SW::image + 0x187644 && stringId == 138, "native scheme name uses string 138");
    *static_cast<const char**>(object) = "User defined";
    ++nameLoadCalls;
    return TRUE;
}

static int defaultLoadCalls = 0;
static void __fastcall NativeDefault(void*, void*)
{
    *reinterpret_cast<const char**>(SW::image + 0x187644) = "Default";
    ++defaultLoadCalls;
}

static INT_PTR CALLBACK DialogProc(HWND window, UINT message, WPARAM wParam, LPARAM)
{
    if (message == WM_COMMAND && LOWORD(wParam) == 1266 && HIWORD(wParam) == CBN_SELCHANGE &&
        SendMessageW(GetDlgItem(window, 1266), CB_GETCURSEL, 0, 0) == 0)
        SW::LoadDefault(nullptr, nullptr); // The real dropdown's Default path calls the shared loader.
    if (message == WM_COMMAND && LOWORD(wParam) == 1003 && HIWORD(wParam) == BN_CLICKED)
        SW::LoadDefault(nullptr, nullptr);
    return FALSE;
}

static void PreviewPanel(HWND panel, const char* path)
{
    if (!GetEnvironmentVariableA("FK_SECRET_PREVIEW", nullptr, 0)) return;
    RECT bounds{}; GetClientRect(panel,&bounds);
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=bounds.right;
    info.bmiHeader.biHeight=bounds.bottom;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=24;
    info.bmiHeader.biCompression=BI_RGB;
    const DWORD length=((bounds.right*3+3)&~3)*bounds.bottom;
    HDC dc=CreateCompatibleDC(nullptr); void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    Check(bitmap && pixels,"preview bitmap");
    HGDIOBJ previous=SelectObject(dc,bitmap);
    FillRect(dc,&bounds,GetSysColorBrush(COLOR_BTNFACE));
    SendMessageW(panel,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
    GdiFlush();
    BITMAPFILEHEADER header{}; header.bfType=0x4D42;
    header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER); header.bfSize=header.bfOffBits+length;
    FILE* file=nullptr; Check(fopen_s(&file,path,"wb")==0 && file,"preview file");
    fwrite(&header,1,sizeof(header),file); fwrite(&info.bmiHeader,1,sizeof(BITMAPINFOHEADER),file);
    fwrite(pixels,1,length,file); fclose(file);
    SelectObject(dc,previous); DeleteObject(bitmap); DeleteDC(dc);
}

static LRESULT CALLBACK CountScrollPaint(HWND window,UINT message,WPARAM wParam,LPARAM lParam,
    UINT_PTR,DWORD_PTR reference)
{
    if(message==WM_PAINT) ++*reinterpret_cast<unsigned*>(reference);
    return DefSubclassProc(window,message,wParam,lParam);
}

static void ScrollTrackingPaintTests(SW::Editor& editor)
{
    unsigned paints=0;
    Check(SetWindowSubclass(editor.content,CountScrollPaint,2,reinterpret_cast<DWORD_PTR>(&paints))!=FALSE,
        "watch content paint during scrollbar tracking");
    SW::Scroll(editor,0);
    const auto properties=SW::secretProperties;
    const auto stocks=SW::secretStocks;
    const auto localBounds=[&](HWND window){
        RECT bounds{}; GetWindowRect(window,&bounds);
        MapWindowPoints(nullptr,editor.content,reinterpret_cast<POINT*>(&bounds),2); return bounds;
    };
    const RECT original=localBounds(editor.propertyControls[SW::Settings::ExplosionBias]);
    // Simulate the DC retained by the native scrollbar's modal tracking loop.
    // Do not pump queued paint messages between scroll notifications.
    HDC tracking=GetWindowDC(editor.panel);
    Check(tracking!=nullptr,"hold native scrollbar owner DC");
    for(int i=0;i<12;++i)
    {
        const int oldScroll=editor.scroll;
        const unsigned oldPaints=paints;
        SendMessageW(editor.panel,WM_VSCROLL,SB_LINEDOWN,0);
        if(editor.scroll!=oldScroll)
            Check(paints>oldPaints,"each scroll finishes its content paint before returning, without a message pump");
        const RECT current=localBounds(editor.propertyControls[SW::Settings::ExplosionBias]);
        Check(EqualRect(&current,&original),"scrolling moves the single content window without relaying out controls");
    }
    ReleaseDC(editor.panel,tracking);
    RemoveWindowSubclass(editor.content,CountScrollPaint,2);
    SW::Scroll(editor,0);
    Check(SW::secretProperties==properties && SW::secretStocks==stocks,"drag paint path preserves weapon settings");
    puts("PASS: immediate scroll paints with a retained scrollbar DC, stable control layout and buffered content");
}

static void RestorePaintTests(SW::Editor& editor)
{
    unsigned paints=0;
    Check(SetWindowSubclass(editor.content,CountScrollPaint,2,reinterpret_cast<DWORD_PTR>(&paints))!=FALSE,
        "watch content repaint after activation");
    const auto stocks=SW::secretStocks;
    const auto properties=SW::secretProperties;
    const HWND root=GetAncestor(editor.window,GA_ROOT);
    const UINT restoreMessage=RegisterWindowMessageW(L"fkSettings.SecretWeapons.RestorePaint");
    const auto dispatchRestore=[&]() {
        MSG message{};
        Check(PeekMessageW(&message,editor.window,restoreMessage,restoreMessage,PM_REMOVE)!=FALSE,
            "activation schedules repaint after native background/focus handling");
        DispatchMessageW(&message);
        Check(!PeekMessageW(&message,editor.window,restoreMessage,restoreMessage,PM_REMOVE),
            "activation messages coalesce into one repaint");
    };
    for(size_t weapon=0;weapon<SW::Weapons.size();++weapon)
    {
        SendMessageW(editor.list,LB_SETCURSEL,38+weapon,0);
        SW::SelectWeapon(editor.object,nullptr);
        for(int position : {0,INT_MAX})
        {
            SW::Scroll(editor,position);
            RedrawWindow(editor.panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
            const int scroll=editor.scroll;
            RECT before{}; GetWindowRect(editor.content,&before);
            // Simulate the old frame being overwritten while inactive. There
            // is deliberately no pending erase/paint region to rescue it.
            HDC dc=GetDC(editor.content);
            Check(dc!=nullptr,"obtain content DC for lost-frame regression");
            RECT client{}; GetClientRect(editor.panel,&client);
            const POINT sample{client.right-6,scroll+6};
            Check(SetPixel(dc,sample.x,sample.y,RGB(13,57,91))!=CLR_INVALID,"overwrite a visible background pixel");
            ReleaseDC(editor.content,dc);
            const unsigned previous=paints;
            SendMessageW(root,WM_ACTIVATEAPP,FALSE,0);
            SendMessageW(root,WM_ACTIVATEAPP,TRUE,0);
            SendMessageW(root,WM_ACTIVATE,WA_ACTIVE,0);
            dispatchRestore();
            Check(paints>previous,"restoring an inactive window paints the whole secret content");
            dc=GetDC(editor.content);
            const COLORREF pixel=GetPixel(dc,sample.x,sample.y);
            ReleaseDC(editor.content,dc);
            Check(pixel==GetSysColor(COLOR_BTNFACE),"restoration replaces stale background pixels with the panel background");
            RECT after{}; GetWindowRect(editor.content,&after);
            Check(editor.scroll==scroll && EqualRect(&before,&after) && editor.secretIndex==weapon,
                "activation repaint preserves the selected weapon, scroll and control geometry");
        }
    }
    Check(SW::secretStocks==stocks && SW::secretProperties==properties,"activation repaint preserves every weapon setting");
    SendMessageW(editor.list,LB_SETCURSEL,38,0); SW::SelectWeapon(editor.object,nullptr);
    SW::Scroll(editor,0);
    ValidateRect(editor.content,nullptr);
    SW::Refresh(editor);
    Check(GetUpdateRect(editor.content,nullptr,FALSE),"zero-scroll layout refresh invalidates content after its no-redraw resize");
    for(int cycle=0;cycle<5;++cycle)
    {
        ShowWindow(root,SW_MINIMIZE);
        Check(IsIconic(root),"minimize the actual Windows dialog");
        ShowWindow(root,SW_RESTORE);
        Check(!IsIconic(root),"restore the actual Windows dialog");
        const unsigned previous=paints;
        dispatchRestore();
        Check(paints>previous && IsWindowVisible(editor.content),"real minimize/restore repaints visible secret controls");
    }
    SendMessageW(root,WM_SIZE,SIZE_RESTORED,0); dispatchRestore();
    SendMessageW(root,WM_DISPLAYCHANGE,32,0); dispatchRestore();
    SendMessageW(root,WM_ACTIVATEAPP,TRUE,0);
    SendMessageW(editor.list,LB_SETCURSEL,0,0); SW::SelectWeapon(editor.object,nullptr);
    dispatchRestore();
    Check(!(GetWindowLongPtrW(editor.panel,GWL_STYLE)&WS_VISIBLE),
        "a queued secret repaint does not reveal the panel after switching to a native weapon");
    SendMessageW(editor.list,LB_SETCURSEL,38,0); SW::SelectWeapon(editor.object,nullptr);
    ShowWindow(editor.window,SW_HIDE);
    SendMessageW(root,WM_ACTIVATEAPP,TRUE,0); dispatchRestore();
    Check(!IsWindowVisible(editor.window),"activation does not reveal a hidden weapon editor");
    ShowWindow(editor.window,SW_SHOW); dispatchRestore();
    RemoveWindowSubclass(editor.content,CountScrollPaint,2);
    puts("PASS: all eight secret panels repaint lost pixels after activation, restore and display changes without altering values or scrolling");
}

static HWND swappingPage=nullptr;
static std::array<BYTE,0x30> swappingPageObject{};
static void __fastcall SwapNativePage(void* object,void*)
{
    const HWND window=SW::ObjectWindow(object);
    Check(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_COMPOSITED,
        "native creation and intermediate paints run inside a composited selection frame");
    const int index=static_cast<int>(SendMessageW(GetDlgItem(window,2014),LB_GETCURSEL,0,0));
    HWND next=CreateDialogParamW(SW::resourceModule,MAKEINTRESOURCEW(4900+index),window,DialogProc,0);
    Check(next!=nullptr && GetDlgItem(next,5001)!=nullptr,"create actual vanilla weapon page with its stock slider");
    RECT bounds{}; GetWindowRect(GetDlgItem(window,1004),&bounds);
    MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&bounds),2);
    MoveWindow(next,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,TRUE);
    // The real handler constructs the replacement before destroying its old
    // page. Force an intermediate paint too, to exercise synchronous drawing.
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    if(swappingPage) DestroyWindow(swappingPage);
    auto slots=reinterpret_cast<void**>(static_cast<BYTE*>(object)+0xa4);
    const int previous=*reinterpret_cast<int*>(static_cast<BYTE*>(object)+0x9c);
    slots[previous]=nullptr;
    swappingPage=next;
    *reinterpret_cast<HWND*>(swappingPageObject.data()+0x1c)=next;
    slots[index]=swappingPageObject.data();
    ShowWindow(next,SW_SHOW);
    *reinterpret_cast<int*>(static_cast<BYTE*>(object)+0x9c)=index;
}

static void NativeSelectionPaintTests(SW::Editor& editor)
{
    const auto original=SW::originalSelect;
    const auto stocks=SW::secretStocks;
    const auto properties=SW::secretProperties;
    const LONG_PTR style=GetWindowLongPtrW(editor.window,GWL_EXSTYLE);
    const int nativeSelection=editor.nativeSelection;
    const int pageIndex=*reinterpret_cast<int*>(static_cast<BYTE*>(editor.object)+0x9c);
    auto slots=reinterpret_cast<void**>(static_cast<BYTE*>(editor.object)+0xa4);
    std::array<void*,38> pages{}; std::copy_n(slots,38,pages.begin());
    unsigned paints=0;
    Check(SetWindowSubclass(editor.window,CountScrollPaint,3,reinterpret_cast<DWORD_PTR>(&paints)),
        "watch native editor paints during selection");
    SW::originalSelect=reinterpret_cast<SW::Select>(SwapNativePage);
    SetFocus(editor.list);
    for(int index=0;index<38;++index)
    {
        SendMessageW(editor.list,LB_SETCURSEL,index,0);
        const unsigned before=paints;
        SW::SelectWeapon(editor.object,nullptr);
        Check(paints>=before+2,"selection completes a final editor paint after intermediate native drawing");
        Check(GetWindowLongPtrW(editor.window,GWL_EXSTYLE)==style &&
            !(GetWindowLongPtrW(swappingPage,GWL_EXSTYLE)&WS_EX_COMPOSITED),
            "selection restores editor styles and leaves the native scrollbar outside compositing");
        Check(IsWindowVisible(swappingPage) && !GetUpdateRect(swappingPage,nullptr,FALSE) &&
            !GetUpdateRect(editor.window,nullptr,FALSE),"the completed native page is visible and fully painted before selection returns");
        Check(GetFocus()==editor.list && editor.nativeSelection==index && !editor.secretSelected,
            "buffering preserves weapon-list focus and native selection");
    }
    DestroyWindow(swappingPage); swappingPage=nullptr;
    std::copy(pages.begin(),pages.end(),slots);
    *reinterpret_cast<int*>(static_cast<BYTE*>(editor.object)+0x9c)=pageIndex;
    editor.nativeSelection=nativeSelection;
    SW::originalSelect=original;
    SendMessageW(editor.list,LB_SETCURSEL,38,0); SW::SelectWeapon(editor.object,nullptr);
    RemoveWindowSubclass(editor.window,CountScrollPaint,3);
    Check(SW::secretStocks==stocks && SW::secretProperties==properties,
        "all vanilla page swaps and the return to secrets preserve settings");
    puts("PASS: buffered swaps of all 38 native dialog resources, synchronous final paint, restored styles, focus and secret transitions");
}

static void EditorTests()
{
    SW::SetLanguage("en");
    // Simulate an edited translation with an accented character.
    SW::strings.strSheepStrike = L"Ataque de Ovelhas \u00e1";
    SW::secretStocks.fill(0);
    SW::loadNativeString = reinterpret_cast<SW::LoadNativeString>(NativeLoadString);
    SW::originalDefault = reinterpret_cast<SW::Select>(NativeDefault);
    INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_BAR_CLASSES };
    Check(InitCommonControlsEx(&controls) != FALSE, "initialize trackbar controls");
    struct Template { DLGTEMPLATE dialog; WORD menu; WORD windowClass; WORD title; } definition{};
    definition.dialog.style = WS_POPUP | WS_CAPTION;
    definition.dialog.cx = 407;
    definition.dialog.cy = 206;
    HWND root = CreateDialogIndirectParamW(GetModuleHandleW(nullptr), &definition.dialog, nullptr, DialogProc, 0);
    Check(root != nullptr, "create outer dialog for focus regression");
    HWND container = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
        0, 0, 600, 360, root, nullptr, nullptr, nullptr);
    definition.dialog.style = WS_CHILD | WS_VISIBLE;
    HWND window = CreateDialogIndirectParamW(GetModuleHandleW(nullptr), &definition.dialog, container, DialogProc, 0);
    Check(window != nullptr, "create hidden editor test dialog");
    HWND list = CreateWindowW(L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LBS_NOTIFY,
        10, 10, 140, 300, window, reinterpret_cast<HMENU>(2014), nullptr, nullptr);
    CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 170, 10, 360, 260,
        window, reinterpret_cast<HMENU>(1004), nullptr, nullptr);
    HWND defaultButton = CreateWindowW(L"BUTTON", L"Default", WS_CHILD | WS_VISIBLE,
        170, 320, 80, 20, window, reinterpret_cast<HMENU>(1003), nullptr, nullptr);
    EnableWindow(defaultButton, FALSE);
    HWND scheme = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        10, 320, 150, 90, window, reinterpret_cast<HMENU>(1266), nullptr, nullptr);
    SendMessageW(scheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Default"));
    SendMessageW(scheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Saved scheme"));
    SendMessageW(scheme, CB_SETCURSEL, 1, 0);
    HWND deleteButton = CreateWindowW(L"BUTTON", L"Delete", WS_CHILD | WS_VISIBLE,
        300, 320, 80, 20, window, reinterpret_cast<HMENU>(1267), nullptr, nullptr);
    for (int i = 0; i < 38; ++i) SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Native weapon"));
    SendMessageW(list, LB_SETCURSEL, 0, 0);
    std::array<BYTE, 0x298> object{};
    std::array<BYTE, 0x30> listObject{};
    std::array<BYTE, 0x30> pageObject{};
    auto page = CreateWindowW(L"STATIC", L"Native page", WS_CHILD | WS_VISIBLE,
        170, 10, 360, 260, window, nullptr, nullptr, nullptr);
    const std::array<HWND, 3> nativeStockControls{
        CreateWindowW(L"STATIC", L"Initial stock", WS_CHILD | WS_VISIBLE,
            9, 5, 190, 13, page, reinterpret_cast<HMENU>(5000), nullptr, nullptr),
        CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_TOP,
            9, 23, 252, 34, page, reinterpret_cast<HMENU>(5001), nullptr, nullptr),
        CreateWindowW(L"STATIC", L"0", WS_CHILD | WS_VISIBLE,
            270, 27, 78, 13, page, reinterpret_cast<HMENU>(5002), nullptr, nullptr) };
    CreateWindowW(L"STATIC",L"Remembered",WS_CHILD|WS_VISIBLE,41,162,200,13,page,reinterpret_cast<HMENU>(5015),nullptr,nullptr);
    CreateWindowW(L"BUTTON",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,9,162,14,13,page,reinterpret_cast<HMENU>(5016),nullptr,nullptr);
    *reinterpret_cast<HWND*>(object.data() + 0x1c) = window;
    *reinterpret_cast<HWND*>(object.data() + 0x25c + 0x1c) = list;
    *reinterpret_cast<void**>(object.data() + 0xa4) = pageObject.data();
    *reinterpret_cast<HWND*>(pageObject.data() + 0x1c) = page;
    *reinterpret_cast<HWND*>(listObject.data() + 0x1c) = list;
    SW::originalSelect = reinterpret_cast<SW::Select>(NativeSelect);
    SW::originalSelection = reinterpret_cast<SW::Selection>(NativeSelection);
    SW::Attach(object.data());
    auto editor = SW::GetEditor(window);
    if (!editor)
        fprintf(stderr, "attach diagnostics: list=%p frame=%p count=%ld error=%lu styles=%lx/%lx\n",
            GetDlgItem(window, 2014), GetDlgItem(window, 1004),
            static_cast<long>(SendMessageW(list, LB_GETCOUNT, 0, 0)), GetLastError(),
            static_cast<long>(GetWindowLongPtrW(window, GWL_EXSTYLE)),
            static_cast<long>(GetWindowLongPtrW(container, GWL_EXSTYLE)));
    Check(editor != nullptr, "attach secret panel");
    Check(SendMessageW(list, LB_GETCOUNT, 0, 0) == 46, "append eight weapons");
    SW::Attach(object.data());
    Check(SendMessageW(list, LB_GETCOUNT, 0, 0) == 46, "no duplicate attachment");
    Check(GetWindowLongW(editor->slider, GWL_STYLE) & TBS_TOP, "upward thumb with ticks above");
    const std::array<HWND, 3> generatedStockControls{
        GetDlgItem(editor->content, 5000), editor->slider, editor->value };
    for (size_t i = 0; i < nativeStockControls.size(); ++i)
    {
        RECT nativeBounds{}, generatedBounds{};
        Check(GetWindowRect(nativeStockControls[i], &nativeBounds) &&
            GetWindowRect(generatedStockControls[i], &generatedBounds) && EqualRect(&nativeBounds, &generatedBounds),
            "generated stock label, trackbar and value match native screen positions and sizes");
    }
    Check(SendMessageW(editor->slider, TBM_GETRANGEMIN, 0, 0) == 0 &&
        SendMessageW(editor->slider, TBM_GETRANGEMAX, 0, 0) == 99, "stock slider allows zero through 99");
    SendMessageW(list, LB_SETCURSEL, 38, 0);
    SW::SelectWeapon(object.data(), nullptr);
    RECT scrollBounds{};
    GetWindowRect(editor->panel, &scrollBounds);
    const POINT scrollPoint{scrollBounds.right - GetSystemMetrics(SM_CXVSCROLL) / 2, scrollBounds.top + 40};
    const LRESULT scrollHit = SendMessageW(editor->panel, WM_NCHITTEST, 0, MAKELPARAM(scrollPoint.x, scrollPoint.y));
    Check(scrollHit == HTVSCROLL, "scrollbar receives non-client mouse input");
    Check(!(GetWindowLongPtrW(editor->panel,GWL_EXSTYLE)&WS_EX_COMPOSITED) &&
        (GetWindowLongPtrW(editor->content,GWL_EXSTYLE)&WS_EX_COMPOSITED),
        "scrollbar owner is outside the buffered content subtree");
    auto boundsInPanel=[&](HWND input) {
        RECT bounds{}; GetWindowRect(input,&bounds);
        MapWindowPoints(nullptr,editor->panel,reinterpret_cast<POINT*>(&bounds),2); return bounds;
    };
    // Independent expected positions for the native fixture's 34px trackbars,
    // 13px readouts and checkbox. Native layout advances slider rows by 51px
    // and checkbox rows by 26px, rather than using the old 65px secret spacing.
    Check(boundsInPanel(editor->propertyLabels[SW::Settings::Delay]).top==56,
        "slider spacing matches native weapon rows");
    Check(boundsInPanel(editor->propertyControls[SW::Settings::Remembered]).top==162 &&
        boundsInPanel(editor->propertyLabels[SW::Settings::Remembered]).left==41 &&
        boundsInPanel(editor->propertyControls[SW::Settings::Remembered]).left==9 &&
        boundsInPanel(editor->propertyLabels[SW::Settings::CrateAmmo]).top==184,
        "Remembered matches native checkbox placement and compact spacing");
    Check(boundsInPanel(editor->propertyLabels[SW::Settings::BlastPower]).top -
        boundsInPanel(editor->propertyLabels[SW::Settings::Damage]).top == 51 &&
        GetNextDlgTabItem(root,editor->propertyControls[SW::Settings::Damage],FALSE)==editor->propertyControls[SW::Settings::BlastPower],
        "Weapon damage immediately precedes Blast power in visual and keyboard order");
    const auto lastRow=boundsInPanel(editor->propertyControls[SW::Settings::ExplosionBias]);
    const auto propertyBytes=SW::secretProperties;
    SendMessageW(editor->panel,WM_VSCROLL,SB_LINEDOWN,0);
    Check(editor->scroll>0,"scrollbar down arrow moves the secret panel");
    SendMessageW(editor->panel,WM_VSCROLL,SB_PAGEDOWN,0);
    Check(boundsInPanel(editor->propertyControls[SW::Settings::ExplosionBias]).top==lastRow.top-editor->scroll,
        "scrolling moves off-screen rows along with visible rows");
    const int savedScroll=editor->scroll;
    SW::Refresh(*editor);
    Check(editor->scroll==savedScroll,"refresh preserves scrollbar position");
    SendMessageW(editor->panel,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
    Check(editor->scroll<savedScroll,"mouse wheel scrolls secret rows");
    SendMessageW(editor->panel,WM_VSCROLL,SB_TOP,0);
    Check(editor->scroll==0 && boundsInPanel(editor->propertyControls[SW::Settings::ExplosionBias]).top==lastRow.top &&
        SW::secretProperties==propertyBytes,"scrolling restores every row without changing settings");
    for (int stock : { 10, 11, 99 })
    {
        SendMessageW(editor->slider, TBM_SETPOS, TRUE, stock);
        SendMessageW(editor->panel, WM_HSCROLL, TB_THUMBPOSITION, reinterpret_cast<LPARAM>(editor->slider));
        char displayed[128]{};
        GetWindowTextA(editor->value, displayed, sizeof(displayed));
        const char* expected = stock == 10 ? "Unlimited" : stock == 11 ? "11" : "99";
        Check(SW::secretStocks[0] == static_cast<uint32_t>(stock) && strcmp(displayed, expected) == 0,
            "10 remains Unlimited; larger stock values display as numbers");
    }
    for (size_t i = 0; i < SW::Weapons.size(); ++i)
    {
        wchar_t name[128]{};
        SendMessageW(list, LB_GETTEXT, 38 + i, reinterpret_cast<LPARAM>(name));
        Check(*SW::Weapons[i].name == name, "localized wide names appended in requested order");
        SendMessageW(list, LB_SETCURSEL, 38 + i, 0);
        SW::SelectWeapon(object.data(), nullptr);
        Check(editor->secretIndex == i && SW::GetSelection(listObject.data(), nullptr) == 0,
            "each secret maps safely to last native page");
        const auto& definition=SW::Settings::Weapons[i];
        HWND previousProperty=editor->slider;
        for(size_t field=0;field<definition.count;++field)
        {
            const HWND input=editor->propertyControls[definition.properties[field]];
            Check(GetNextDlgTabItem(editor->panel,previousProperty,FALSE)==input,
                "serialized property order matches frontend keyboard order");
            Check(boundsInPanel(input).top>boundsInPanel(previousProperty).top,
                "serialized property order matches frontend top-to-bottom positions");
            previousProperty=input;
        }
        for (size_t p=0; p<SW::Settings::None; ++p)
        {
            bool present=false;
            for(size_t f=0; f<definition.count; ++f) if(definition.properties[f]==p) present=true;
            Check(((GetWindowLongW(editor->propertyControls[p],GWL_STYLE)&WS_VISIBLE)!=0)==present,
                "only applicable weapon controls are visible (including Remembered and Nuclear exclusions)");
        }
        for (size_t f=0; f<definition.count; ++f)
        {
            const auto property=definition.properties[f];
            HWND input=editor->propertyControls[property];
            const int value=property==SW::Settings::Remembered ? 1 : SW::Settings::Width(property)==2 ? 8765 :
                property==SW::Settings::OverrideFuse ? 27 : property==SW::Settings::LandSinkRate ? 255 : SW::Settings::Minimum(property);
            if(property==SW::Settings::Remembered)
            {
                SendMessageW(input,BM_SETCHECK,BST_CHECKED,0);
                SendMessageW(editor->panel,WM_COMMAND,MAKEWPARAM(SW::LabelId(property)+1,BN_CLICKED),reinterpret_cast<LPARAM>(input));
            }
            else
            {
                Check(SendMessageW(input,TBM_GETRANGEMIN,0,0)==SW::Settings::Minimum(property) &&
                    SendMessageW(input,TBM_GETRANGEMAX,0,0)==SW::Settings::Maximum(property),"property slider range");
                SendMessageW(input,TBM_SETPOS,TRUE,value);
                SendMessageW(editor->panel,WM_HSCROLL,TB_THUMBPOSITION,reinterpret_cast<LPARAM>(input));
            }
            Check(SW::Settings::Get(SW::secretProperties,i,property)==value,"property control writes its own byte immediately");
            SetFocus(input);
            RECT bounds{},client{};
            GetWindowRect(input,&bounds); MapWindowPoints(nullptr,editor->panel,reinterpret_cast<POINT*>(&bounds),2);
            GetClientRect(editor->panel,&client);
            Check(bounds.top>=0 && bounds.bottom<=client.bottom,"keyboard focus scrolls input into view");
        }
        SendMessageW(editor->slider, TBM_SETPOS, TRUE, i + 1);
        SendMessageW(editor->panel, WM_HSCROLL, TB_THUMBPOSITION, reinterpret_cast<LPARAM>(editor->slider));
        SetFocus(editor->slider);
        SendMessageW(root, WM_ACTIVATE, WA_INACTIVE, 0);
    }
    for (size_t i = 0; i < SW::Weapons.size(); ++i)
    {
        SendMessageW(list, LB_SETCURSEL, 38 + i, 0);
        SW::SelectWeapon(object.data(), nullptr);
        Check(SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == static_cast<LRESULT>(i + 1), "independent stock restored on selection");
    }
    if (GetEnvironmentVariableA("FK_SECRET_PREVIEW", nullptr, 0))
    {
        SW::secretProperties=SW::Settings::Defaults();
        SendMessageW(list,LB_SETCURSEL,38,0); SW::SelectWeapon(object.data(),nullptr);
        SW::Scroll(*editor,0); PreviewPanel(editor->panel,"Release/secret-salvation-top.bmp");
        SW::Scroll(*editor,INT_MAX); PreviewPanel(editor->panel,"Release/secret-salvation-bottom.bmp");
        SendMessageW(list,LB_SETCURSEL,39,0); SW::SelectWeapon(object.data(),nullptr);
        SW::Scroll(*editor,INT_MAX); PreviewPanel(editor->panel,"Release/secret-air-bottom.bmp");
        SendMessageW(list,LB_SETCURSEL,42,0); SW::SelectWeapon(object.data(),nullptr);
        SW::Scroll(*editor,INT_MAX); PreviewPanel(editor->panel,"Release/secret-cloned-bottom.bmp");
        SendMessageW(list,LB_SETCURSEL,45,0); SW::SelectWeapon(object.data(),nullptr);
        SW::Scroll(*editor,INT_MAX); PreviewPanel(editor->panel,"Release/secret-magic-bottom.bmp");
        SendMessageW(list,LB_SETCURSEL,44,0); SW::SelectWeapon(object.data(),nullptr);
        SW::Scroll(*editor,INT_MAX); PreviewPanel(editor->panel,"Release/secret-nuclear-bottom.bmp");
        SendMessageW(list,LB_SETCURSEL,45,0); SW::SelectWeapon(object.data(),nullptr);
    }
    const auto stocksBeforeLanguage = SW::secretStocks;
    const LRESULT selectionBeforeLanguage = SendMessageW(list, LB_GETCURSEL, 0, 0);
    const LRESULT topBeforeLanguage = SendMessageW(list, LB_GETTOPINDEX, 0, 0);
    const int nameLoadsBeforeLanguage = nameLoadCalls;
    SW::SetLanguage("pt\r\n");
    wchar_t refreshedName[128]{};
    SendMessageW(list, LB_GETTEXT, 40, reinterpret_cast<LPARAM>(refreshedName));
    Check(wcscmp(refreshedName, L"Ataque Ovelhas") == 0, "language update refreshes an existing editor with Portuguese names");
    SendMessageW(list, LB_GETTEXT, 0, reinterpret_cast<LPARAM>(refreshedName));
    Check(wcscmp(refreshedName, L"Native weapon") == 0 && SendMessageW(list, LB_GETCOUNT, 0, 0) == 46,
        "language update preserves native weapon names and list size");
    Check(SW::secretStocks == stocksBeforeLanguage && nameLoadCalls == nameLoadsBeforeLanguage &&
        SendMessageW(list, LB_GETCURSEL, 0, 0) == selectionBeforeLanguage &&
        SendMessageW(list, LB_GETTOPINDEX, 0, 0) == topBeforeLanguage && editor->secretSelected && editor->secretIndex == 7 &&
        SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == 8,
        "language update preserves stocks, scheme state, selected weapon and scroll position");
    Check(IsWindowEnabled(defaultButton), "stock changes enable Default");
    Check(strcmp(*reinterpret_cast<const char**>(SW::image + 0x187644), "User defined") == 0 && nameLoadCalls > 0,
        "secret-only edit updates the native stored scheme name");
    char editorSchemeName[128]{};
    GetWindowTextA(scheme, editorSchemeName, sizeof(editorSchemeName));
    Check(SendMessageW(scheme, CB_GETCURSEL, 0, 0) == 1 && strcmp(editorSchemeName, "Saved scheme") == 0 &&
        IsWindowEnabled(deleteButton), "secret edits preserve editor scheme name, selection, and Delete state");
    const int beforeNoOp = nameLoadCalls;
    SendMessageW(editor->panel, WM_HSCROLL, TB_ENDTRACK, reinterpret_cast<LPARAM>(editor->slider));
    Check(nameLoadCalls == beforeNoOp, "unchanged stock does not relabel the scheme");
    SendMessageW(scheme, CB_SETCURSEL, 0, 0);
    SendMessageW(window, WM_COMMAND, MAKEWPARAM(1266, CBN_SELCHANGE), reinterpret_cast<LPARAM>(scheme));
    Check(defaultLoadCalls > 0 && SW::secretStocks == decltype(SW::secretStocks){} &&
        SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == 0,
        "selecting Default calls shared loader and clears all eight stocks");
    SW::secretStocks.fill(5);
    SW::Refresh(*editor);
    SW::LoadDefault(nullptr, nullptr); // Selection on Game controls sends no editor WM_COMMAND.
    Check(SW::secretStocks == decltype(SW::secretStocks){} && SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == 0,
        "Default loaded outside the editor immediately refreshes its stock display");
    FILE* reloadFixture = nullptr;
    Check(fopen_s(&reloadFixture, "Release/secret-weapons-test.wep", "w+b") == 0, "open editor reload fixture");
    for (size_t i = 0; i < SW::Weapons.size(); ++i) SW::secretStocks[i] = static_cast<uint32_t>(i + 1);
    const auto savedStocks = SW::secretStocks;
    auto payload = SW::image + 0x187648;
    Check(SW::WriteFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, reloadFixture) == 38,
        "save named scheme stock fixture");
    SW::secretStocks.fill(0);
    SW::Refresh(*editor);
    rewind(reloadFixture);
    const int beforeReload = nameLoadCalls;
    Check(SW::ReadFile(payload, SW::WeaponRecordSize, SW::NativeWeaponCount, reloadFixture) == 38 &&
        SW::secretStocks == savedStocks && SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == 8 &&
        nameLoadCalls == beforeReload, "saved scheme reload refreshes panel without marking it User defined");
    fclose(reloadFixture);
    SW::secretStocks.fill(6);
    SendMessageW(window, WM_COMMAND, MAKEWPARAM(1003, BN_CLICKED), reinterpret_cast<LPARAM>(defaultButton));
    Check(SW::secretStocks == decltype(SW::secretStocks){} && SendMessageW(editor->slider, TBM_GETPOS, 0, 0) == 0,
        "Default clears every secret stock and refreshes selected slider");
    SendMessageW(list, LB_SETCURSEL, 38, 0);
    SW::SelectWeapon(object.data(), nullptr);
    Check(editor->secretSelected, "select Salvation Army");
    Check((GetWindowLongW(page, GWL_STYLE) & WS_VISIBLE) == 0, "hide native page");
    Check((GetWindowLongW(editor->panel, GWL_STYLE) & WS_VISIBLE) != 0, "show secret panel");
    ShowWindow(root, SW_SHOWNOACTIVATE);
    ScrollTrackingPaintTests(*editor);
    RestorePaintTests(*editor);
    NativeSelectionPaintTests(*editor);
    Check((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_CONTROLPARENT) &&
        (GetWindowLongPtrW(container, GWL_EXSTYLE) & WS_EX_CONTROLPARENT),
        "all ancestors of stock slider participate in outer dialog navigation");
    Check(GetNextDlgTabItem(root, editor->slider, TRUE) == list,
        "Windows reverse traversal from stock slider returns to weapon list");
    Check(GetNextDlgTabItem(root, list, FALSE) == editor->slider,
        "Windows forward traversal can rediscover focused stock slider");
    SetFocus(editor->slider);
    Check(GetFocus() == editor->slider, "stock slider has focus for deactivation regression");
    SendMessageW(root, WM_ACTIVATE, WA_INACTIVE, 0);
    Check(SW::GetSelection(listObject.data(), nullptr) == 0, "save/load safely index native array");
    SendMessageW(editor->slider, TBM_SETPOS, TRUE, 7);
    SendMessageW(editor->panel, WM_HSCROLL, TB_THUMBPOSITION, reinterpret_cast<LPARAM>(editor->slider));
    Check(SW::secretStocks[0] == 7, "slider edits selected stock");
    Check(SW::image[0x1b4e6c] == 0, "stock is committed immediately without pending native edits");
    SetFocus(editor->slider);
    SendMessageW(root, WM_ACTIVATE, WA_INACTIVE, 0);
    ActivationTests(object.data(), *editor, pageObject.data());
    SendMessageW(list, LB_SETCURSEL, 0, 0);
    SW::SelectWeapon(object.data(), nullptr);
    Check(!editor->secretSelected && (GetWindowLongW(page, GWL_STYLE) & WS_VISIBLE), "restore same native page");
    Check(GetFocus() == list, "move focus off secret controls before hiding them");
    SendMessageW(list, LB_SETCURSEL, 38, 0);
    SW::SelectWeapon(object.data(), nullptr);
    SendMessageW(list, LB_SETCURSEL, 1, 0);
    SW::SelectWeapon(object.data(), nullptr);
    Check(editor->nativeSelection == 1 && SW::GetSelection(listObject.data(), nullptr) == 1, "switch to different native weapon");
    Check(nativeSelectCalls > 0, "native selection handler remains active");
    const auto previousResources=SW::resourceModule;
    const auto previousProperties=SW::secretProperties;
    const auto previousStocks=SW::secretStocks;
    const int nativeLabelIds[]{5040,5005,5010,5015,5025,5035,5045,5050,5160,5165,5075,5090,5080,5085,5095,5055,5060,2077};
    for(const auto& path:nativeResourcePaths)
    {
        HMODULE translated=LoadLibraryExA(path.c_str(),nullptr,LOAD_LIBRARY_AS_DATAFILE);
        Check(translated!=nullptr,"load translated frontend string table");
        SW::resourceModule=translated;
        for(size_t i=0;i<SW::Weapons.size();++i)
        {
            SendMessageW(list,LB_SETCURSEL,38+i,0); SW::SelectWeapon(object.data(),nullptr);
            SW::secretStocks[i]=10;
            SW::Scroll(*editor,INT_MAX);
            const int scrollBeforeLanguage=editor->scroll;
            SW::SetLanguage("en"); // Refresh labels after the native resource module changes.
            Check(editor->scroll==scrollBeforeLanguage && SW::secretProperties==previousProperties,
                "language refresh preserves scrolling and all seventy property bytes");
            wchar_t expected[512]{},actual[512]{};
            LoadStringW(translated,5000,expected,512);
            GetWindowTextW(GetDlgItem(editor->content,5000),actual,512);
            Check(wcscmp(actual,expected)==0,"Initial stock uses native Unicode string 5000");
            LoadStringW(translated,4950,expected,512);
            GetWindowTextW(editor->value,actual,512);
            Check(wcscmp(actual,expected)==0,"Unlimited uses native Unicode string 4950");
            const auto& definition=SW::Settings::Weapons[i];
            for(size_t f=0;f<definition.count;++f)
            {
                const auto property=definition.properties[f];
                expected[0]=0; LoadStringW(translated,nativeLabelIds[property],expected,512);
                GetWindowTextW(editor->propertyLabels[property],actual,512);
                Check(wcscmp(actual,expected)==0,"every secret property uses exactly its vanilla caption string ID");
                Check(GetDlgCtrlID(editor->propertyControls[property])==nativeLabelIds[property]+1,
                    "native input IDs preserve existing hint string IDs");
                if(property==SW::Settings::LandSinkRate || SW::Settings::Width(property)==2)
                {
                    HWND readout=editor->propertyValues[property];
                    GetWindowTextW(readout,actual,512);
                    SW::PropertyText(property,SW::Settings::Get(SW::secretProperties,i,property),expected);
                    Check(wcscmp(actual,expected)==0,"translated unit readout matches its current value");
                    HDC dc=GetDC(readout);
                    const auto font=reinterpret_cast<HFONT>(SendMessageW(readout,WM_GETFONT,0,0));
                    const auto previous=font ? SelectObject(dc,font) : nullptr;
                    SIZE extent{}; GetTextExtentPoint32W(dc,actual,static_cast<int>(wcslen(actual)),&extent);
                    RECT available{}; GetClientRect(readout,&available);
                    if(previous) SelectObject(dc,previous); ReleaseDC(readout,dc);
                    Check(extent.cx<=available.right,"localized Pixels/Seconds suffix fits the readout without clipping");
                }
            }
        }
        Check(SW::NativeText(0xFFFF).empty(),"missing native strings are not replaced with hardcoded English");
        SW::resourceModule=previousResources;
        FreeLibrary(translated);
    }
    SW::secretStocks=previousStocks;
    SW::secretProperties=previousProperties;
    SW::Refresh(*editor);
    printf("PASS: native Unicode captions, value strings, hint IDs and refresh across %zu frontend resources\n",nativeResourcePaths.size());
    const auto editorSubclassId=reinterpret_cast<UINT_PTR>(editor);
    DestroyWindow(window);
    DWORD_PTR rootReference=0;
    Check(!GetWindowSubclass(root,SW::RootProc,editorSubclassId,&rootReference),"detach activation observer when editor closes");
    Check(SW::GetEditor(window) == nullptr, "remove editor context on close");
    Check(SW::editorWindows.empty(), "remove editor from scheme refresh registry on close");
    Check(!(GetWindowLongPtrW(container, GWL_EXSTYLE) & WS_EX_CONTROLPARENT),
        "restore original ancestor navigation style on editor destruction");
    DestroyWindow(root);
    puts("PASS: independent stocks, Default from dropdown/outside editor, User defined naming, saved-scheme refresh, and Windows focus traversal");
}

static void FrontendHookTests(const char* path)
{
    // SEC_IMAGE maps the supplied executable without running its entry point or
    // DLL imports. Hook changes are private to this mapping, never written back.
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(file != INVALID_HANDLE_VALUE, "open supplied frontend for hook validation");
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
    Check(mapping != nullptr, "map supplied frontend image");
    BYTE* frontend = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    Check(frontend != nullptr, "view supplied frontend image");
    frontendFixture = frontend;
    EditorTests();
    frontendFixture = nullptr;
    Check(MH_Initialize() == MH_OK, "initialize MinHook for real image validation");
    std::array<BYTE, 12> before{};
    memcpy(before.data(), frontend + 0x975b0, before.size());
    std::array<BYTE, 9> defaultBefore{};
    memcpy(defaultBefore.data(), frontend + 0x1e698, defaultBefore.size());
    const std::array<size_t, 4> networkSites{ 0x1e29a, 0x1e3c4, 0x39e41, 0x3975e };
    std::array<std::array<BYTE, 10>, 4> networkBefore{};
    for (size_t i = 0; i < networkSites.size(); ++i)
        memcpy(networkBefore[i].data(), frontend + networkSites[i], networkBefore[i].size());
    for (size_t corrupted = 0; corrupted < networkSites.size(); ++corrupted)
    {
        DWORD old;
        Check(VirtualProtect(frontend + networkSites[corrupted], 1, PAGE_EXECUTE_READWRITE, &old) != FALSE, "make network signature fixture writable");
        frontend[networkSites[corrupted]] = 0x90;
        Check(!FN::InstallInImage(frontend), "shared network module rejects unsupported signature before installing hooks");
        frontend[networkSites[corrupted]] = networkBefore[corrupted][0];
        VirtualProtect(frontend + networkSites[corrupted], 1, old, &old);
        for (size_t i = 0; i < networkSites.size(); ++i)
            Check(!memcmp(networkBefore[i].data(), frontend + networkSites[i], networkBefore[i].size()), "network signature rejection leaves every shared hook site unchanged");
    }
    DWORD readyProtection;
    Check(VirtualProtect(frontend + 0x1e32f, 1, PAGE_EXECUTE_READWRITE, &readyProtection), "prepare joining sender signature check");
    const BYTE readyByte = frontend[0x1e32f]; frontend[0x1e32f] = 0x90;
    Check(!FN::InstallInImage(frontend), "shared network module validates the joining-player sender before enabling requests");
    frontend[0x1e32f] = readyByte;
    VirtualProtect(frontend + 0x1e32f, 1, readyProtection, &readyProtection);
    for (size_t i = 0; i < networkSites.size(); ++i)
        Check(!memcmp(networkBefore[i].data(), frontend + networkSites[i], networkBefore[i].size()), "joining sender rejection leaves all shared hook sites unchanged");
    Check((SW::InstallInImage(frontend) && FN::InstallInImage(frontend)), "seven weapon hooks and four shared network hooks install against supplied frontend");
    for (size_t i = 0; i < networkSites.size(); ++i)
        Check(memcmp(networkBefore[i].data(), frontend + networkSites[i], networkBefore[i].size()) != 0,
            "network send/receive detour enabled");
    Check(memcmp(before.data(), frontend + 0x975b0, before.size()) != 0, "native write detour enabled");
    Check(memcmp(defaultBefore.data(), frontend + 0x1e698, defaultBefore.size()) != 0,
        "shared Default loader used by both scheme dropdowns is hooked");
    Check(MH_Uninitialize() == MH_OK, "remove test hooks");
    for (size_t i = 0; i < networkSites.size(); ++i)
        Check(memcmp(networkBefore[i].data(), frontend + networkSites[i], networkBefore[i].size()) == 0,
            "network send/receive native code restored");
    Check(memcmp(before.data(), frontend + 0x975b0, before.size()) == 0, "native code restored after hook test");
    Check(memcmp(defaultBefore.data(), frontend + 0x1e698, defaultBefore.size()) == 0,
        "shared Default loader restored after hook test");
    UnmapViewOfFile(frontend);
    CloseHandle(mapping);
    CloseHandle(file);
    puts("PASS: all eleven MinHook detours install and restore on a non-running mapping of the supplied frontend");
}

int main(int argc, char** argv)
{
    try
    {
        std::vector<BYTE> image(0x5b8000);
        FN::image = SW::image = image.data();
        Check(argc>1,"supply a native frontend resource path");
        SW::resourceModule=LoadLibraryExA(argv[1],nullptr,LOAD_LIBRARY_AS_DATAFILE);
        Check(SW::resourceModule!=nullptr,"load native frontend captions");
        for(int i=1;i<argc;++i) nativeResourcePaths.emplace_back(argv[i]);
        LanguageTests();
        SchemeTests();
        PartialSchemeTests();
        PropertyTests();
        for(int i=1;i<argc;++i) PropertyTextTests(argv[i]);
        StockTests();
        NetworkTests();
        EditorTests();
        puts("PASS: scheme round trips, legacy/corrupt schemes, team stock offsets, unlimited, replenishment, editor selection and cleanup");
        if (argc > 1) FrontendHookTests(argv[1]);
        FreeLibrary(SW::resourceModule);
        return 0;
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
