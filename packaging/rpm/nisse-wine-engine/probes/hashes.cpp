/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Check sums (Windows.Security.Cryptography.Core) and the helpers that turn buffers into text and back (CryptographicBuffer). Prints what each call gives. C++/WinRT. */
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Security.Cryptography.Core.h>
#include <stdio.h>
#include <string>
using namespace winrt;
using namespace winrt::Windows::Storage::Streams;
using namespace winrt::Windows::Security::Cryptography;
using namespace winrt::Windows::Security::Cryptography::Core;
using CB = CryptographicBuffer;

static std::string text(hstring const &h) { std::string o; for (wchar_t c : h) { char b[8]; if (c >= 32 && c < 127) o += char(c); else { snprintf(b, 8, "<%04x>", unsigned(c)); o += b; } } return "'" + o + "'"; }
static std::string hex(IBuffer const &b) { if (!b) return "nothing"; std::string o = "[" + std::to_string(b.Length()) + "/" + std::to_string(b.Capacity()) + "] "; char t[4]; for (uint32_t i = 0; i < b.Length(); i++) { snprintf(t, 4, "%02x", b.data()[i]); o += t; } return o; }
static IBuffer bytes(std::string const &s) { Buffer b(uint32_t(s.size())); memcpy(b.data(), s.data(), s.size()); b.Length(uint32_t(s.size())); return b; }
#define TRY(what, ...) try { __VA_ARGS__; } catch (hresult_error const &e) { printf("%s: error %08x\n", what, unsigned(e.code())); }

int wmain() {
    init_apartment();
    for (auto n : { HashAlgorithmNames::Md5(), HashAlgorithmNames::Sha1(), HashAlgorithmNames::Sha256(), HashAlgorithmNames::Sha384(), HashAlgorithmNames::Sha512() }) {
        auto p = HashAlgorithmProvider::OpenAlgorithm(n); printf("%s: %s %u, abc %s\n", text(n).c_str(), text(p.AlgorithmName()).c_str(), p.HashLength(), hex(p.HashData(bytes("abc"))).c_str());
        TRY("empty", printf("  empty %s\n", hex(p.HashData(bytes(""))).c_str())); TRY("  nothing", printf("  nothing %s\n", hex(p.HashData(nullptr)).c_str()));
    }
    for (auto n : { L"", L"sha256", L"Sha1", L"MD2", L"MD4", L"SHA224", L"SHA3-256", L"AES", L"RNG", L"HMAC_SHA256", L"nisse", L"SHA256 " }) TRY(text(n).c_str(), auto p = HashAlgorithmProvider::OpenAlgorithm(n); printf("%s: %s %u\n", text(n).c_str(), text(p.AlgorithmName()).c_str(), p.HashLength()));
    auto p = HashAlgorithmProvider::OpenAlgorithm(L"SHA1"); auto h = p.CreateHash();
    printf("classes %s %s, agile %d %d\n", text(get_class_name(p)).c_str(), text(get_class_name(h)).c_str(), !!p.try_as<impl::IAgileObject>(), !!h.try_as<impl::IAgileObject>());
    h.Append(bytes("a")); h.Append(bytes("")); TRY("append nothing", h.Append(nullptr); printf("append nothing: fine\n")); h.Append(bytes("bc"));
    TRY("value", printf("in parts %s\n", hex(h.GetValueAndReset()).c_str())); TRY("again", printf("again %s\n", hex(h.GetValueAndReset()).c_str())); h.Append(bytes("abc")); TRY("reused", printf("reused %s\n", hex(h.GetValueAndReset()).c_str()));

    TRY("compare", printf("compare %d %d %d %d\n", CB::Compare(bytes("ab"), bytes("ab")), CB::Compare(bytes("ab"), bytes("ac")), CB::Compare(bytes("ab"), bytes("abc")), CB::Compare(bytes(""), bytes(""))));
    TRY("compare with nothing", printf("compare with nothing %d\n", CB::Compare(bytes("ab"), nullptr))); TRY("compare nothing with nothing", printf("nothing with nothing %d\n", CB::Compare(nullptr, nullptr))); TRY("compare nothing with empty", printf("nothing with empty %d\n", CB::Compare(nullptr, bytes(""))));
    TRY("random", auto a = CB::GenerateRandom(16); auto b = CB::GenerateRandom(16); printf("random %u/%u different %d\n", a.Length(), a.Capacity(), !CB::Compare(a, b))); TRY("random 0", printf("random 0 %s\n", hex(CB::GenerateRandom(0)).c_str()));
    TRY("number", printf("numbers different %d\n", CB::GenerateRandomNumber() != CB::GenerateRandomNumber()));
    TRY("from bytes", printf("from bytes %s\n", hex(CB::CreateFromByteArray({ 1, 2, 255 })).c_str())); TRY("from none", printf("from none %s\n", hex(CB::CreateFromByteArray({})).c_str()));
    TRY("to bytes", com_array<uint8_t> a; CB::CopyToByteArray(bytes("abc"), a); printf("to bytes %u %02x\n", a.size(), a[2])); TRY("to none", com_array<uint8_t> a; CB::CopyToByteArray(bytes(""), a); printf("to none %u %d\n", a.size(), a.data() != nullptr)); TRY("to bytes of nothing", com_array<uint8_t> a; CB::CopyToByteArray(nullptr, a); printf("to bytes of nothing %u %d\n", a.size(), a.data() != nullptr));
    for (auto s : { L"", L"00ff10", L"AbCd", L"0", L"abc", L"0x0102", L" 01 02 ", L"01 02", L"01-02", L"01,02", L"zz", L"01zz", L"0102\n", L"01\t02", L"0000 01 02" }) TRY(("hex " + text(s)).c_str(), printf("hex %s: %s\n", text(s).c_str(), hex(CB::DecodeFromHexString(s)).c_str()));
    TRY("to hex", printf("to hex %s %s\n", text(CB::EncodeToHexString(bytes("\xff\x01z"))).c_str(), text(CB::EncodeToHexString(bytes(""))).c_str())); TRY("nothing to hex", printf("nothing to hex %s\n", text(CB::EncodeToHexString(nullptr)).c_str()));
    TRY("long to hex", printf("long to hex %u\n", CB::EncodeToHexString(bytes(std::string(100, 'x'))).size()));
    for (auto s : { L"", L"YWJj", L"YWI=", L"YQ==", L"YQ=", L"YQ", L"YWJjZA", L" YWJj ", L"YW Jj", L"YWJj\r\nYWJj", L"Y-_j", L"Y+/j", L"*", L"Y", L"YWJj=", L"YWJjYQ==YWJj", L"-----BEGIN X-----\nYWJj\n-----END X-----" }) TRY(("base64 " + text(s)).c_str(), printf("base64 %s: %s\n", text(s).c_str(), hex(CB::DecodeFromBase64String(s)).c_str()));
    TRY("to base64", printf("to base64 %s %s\n", text(CB::EncodeToBase64String(bytes("ab"))).c_str(), text(CB::EncodeToBase64String(bytes(""))).c_str())); TRY("nothing to base64", printf("nothing to base64 %s\n", text(CB::EncodeToBase64String(nullptr)).c_str()));
    TRY("long to base64", printf("long to base64 %u\n", CB::EncodeToBase64String(bytes(std::string(100, 'x'))).size()));
    for (int e = -1; e < 4; e++) for (auto s : { std::wstring(L""), std::wstring(L"a\u00fc\u20ac"), std::wstring(L"a\0b", 3), std::wstring(L"\xd83d\xde00"), std::wstring(L"x\xd83dy") }) { auto w = "encoding " + std::to_string(e) + " " + text(hstring(s)); TRY(w.c_str(), printf("%s: %s\n", w.c_str(), hex(CB::ConvertStringToBinary(s, BinaryStringEncoding(e))).c_str())); }
    for (int e = -1; e < 4; e++) for (auto s : { std::string(""), std::string("ab"), std::string("abc"), std::string("a\0b\0", 4), std::string("\0a\0b", 4), std::string("\xc3\xbc"), std::string("\xff\xfe\x61\x00", 4), std::string("\xfe\xff\x00\x61", 4), std::string("\xef\xbb\xbfz"), std::string("a\xff"), std::string("\x3d\xd8", 2) }) { auto w = "from encoding " + std::to_string(e) + " " + hex(bytes(s)); TRY(w.c_str(), printf("%s: %s\n", w.c_str(), text(CB::ConvertBinaryToString(BinaryStringEncoding(e), bytes(s))).c_str())); }
    TRY("nothing to text", printf("nothing to text %s\n", text(CB::ConvertBinaryToString(BinaryStringEncoding::Utf8, nullptr)).c_str()));
    TRY("class", printf("buffer is %s\n", text(get_class_name(CB::GenerateRandom(4))).c_str()));
}
