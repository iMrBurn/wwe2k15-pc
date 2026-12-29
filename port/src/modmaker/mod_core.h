// Mod Maker core (no UI): changes inside the game's archives, kept as a patch mod.
//
// A .svrmod here is a zip: manifest.txt and changes/N.bin. It holds only what the mod's author put in, plus
// where it goes; the player's own archive is rebuilt on their PC, into mods\<same path>. No game data travels.
//
// The game finds an entry of its archives by its place (plist360.arc lists every entry's sector and size), so a
// rebuilt archive is written over the original entry by entry, and an entry may not grow (from WWE '12 PC's
// pac_page.h, itself on Kaiko's svrfmt readers).
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "../launcher/inflate.h"
#include "bpe_like.h"
#include "svrfmt/archive.h"
#include "svrfmt/texture.h"
#include "svrfmt/xcompress.h"
#include "zlib_like.h"

namespace mm {

namespace fs = std::filesystem;
using svrfmt::Bytes;

// (The project builds with /Zc:char8_t-: there is no std::u8string.)
inline std::string U8(const fs::path& p) {
  const std::wstring w = p.generic_wstring();
  std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
  return s;
}
inline fs::path FromU8(const std::string& s) {
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
  return fs::path(w);
}

inline bool ReadAll(const fs::path& p, Bytes& out) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const std::streamoff n = f.tellg();
  if (n < 0) return false;
  out.resize(size_t(n));
  f.seekg(0);
  return n == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), n));
}

// Written beside first, then renamed: a failed write leaves the old file.
inline bool WriteAll(const fs::path& p, const Bytes& data) {
  std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  fs::path tmp = p;
  tmp += L".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    if (!f) return false;
  }
  if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------- changes

struct Change {
  std::string pac;    // "pac/menu/menu.pac"
  std::string node;   // child indices from the archive's root: "12/3/0"
  std::string label;  // the entry's name there, checked before writing
  int picture = -1;   // which picture of a texture bundle; -1: the whole entry
  Bytes data;         // the new bytes (unpacked)
};

inline std::string Label(const svrfmt::ArcNode& n) {
  const std::string name = n.name.empty() ? std::to_string(n.id) : n.name;
  return n.group.empty() ? name : n.group + " / " + name;
}

inline svrfmt::ArcNode* Find(svrfmt::Archive& a, const std::string& path) {
  svrfmt::ArcNode* n = &a.root;
  size_t at = 0;
  while (at < path.size()) {
    const size_t i = size_t(std::strtoul(path.c_str() + at, nullptr, 10));
    if (!n->parsed && !svrfmt::ArchiveExpand(*n)) return nullptr;
    if (i >= n->kids.size()) return nullptr;
    n = &n->kids[i];
    const size_t slash = path.find('/', at);
    at = slash == std::string::npos ? path.size() : slash + 1;
  }
  return n == &a.root ? nullptr : n;
}

// One change made in an opened archive. "" or why it can't be.
inline std::string Apply(svrfmt::Archive& a, const Change& c) {
  svrfmt::ArcNode* n = Find(a, c.node);
  if (!n || Label(*n) != c.label) return "entry not found: " + c.label + " (another version of the file?)";
  Bytes raw = c.data;
  if (c.picture >= 0) {
    raw = svrfmt::ArchiveData(*n);
    if (!svrfmt::IsTextureBundle(raw) || uint32_t(c.picture) >= svrfmt::Le32(raw.data()) ||
        16 + 32 * size_t(c.picture + 1) > raw.size())
      return c.label + ": not the texture list this change was made for";
    const uint8_t* r = &raw[16 + 32 * size_t(c.picture)];
    const size_t size = svrfmt::Le32(r + 20), off = svrfmt::Le32(r + 24);
    if (size != c.data.size() || off + size > raw.size()) return c.label + ": the picture's size differs";
    std::copy(c.data.begin(), c.data.end(), raw.begin() + ptrdiff_t(off));
  }
  const Bytes old = n->stored;
  svrfmt::ArchiveReplace(*n, raw);
  if (svrfmt::IsBpe(old) && n->wrap == svrfmt::ArcWrap::Bpe)
    n->stored = bpe_like::EncodeLike(raw, old);  // (the unchanged blocks kept: much less growth)
  else if (zlib_like::IsZlib(old) && n->wrap == svrfmt::ArcWrap::Zlib)
    n->stored = zlib_like::Encode(raw);  // (svrfmt writes these stored: far too big)
  return {};
}

// `saved` (the rebuilt archive) written over `orig`: every top-level entry keeps its place and its size in the
// table (zeros after a smaller one).
inline std::string InPlace(const Bytes& orig, const Bytes& saved, Bytes& out) {
  std::vector<svrfmt::EpacRow> was, now;
  if (orig.size() < 0x4000 || saved.size() < 0x4000 || !svrfmt::EpacTable(orig, orig.size(), was) ||
      !svrfmt::EpacTable(saved, saved.size(), now))
    return "only EPAC / EPK8 archives can be changed";
  if (was.size() != now.size()) return "the number of entries changed";
  out = orig;
  for (size_t i = 0; i < now.size(); ++i) {
    const auto &a = was[i], &b = now[i];
    if (a.group != b.group || a.name != b.name) return "the entries' order changed";
    if (a.offset + a.size > orig.size() || b.offset + b.size > saved.size()) return "the table points past the file";
    const auto ob = orig.begin() + ptrdiff_t(a.offset);
    Bytes entry(saved.begin() + ptrdiff_t(b.offset), saved.begin() + ptrdiff_t(b.offset + b.size));
    if (b.size == a.size && std::equal(entry.begin(), entry.end(), ob)) continue;
    const Bytes old(ob, ob + ptrdiff_t(a.size));
    Bytes raw;
    if (svrfmt::IsBpe(entry) && svrfmt::IsBpe(old) && svrfmt::BpeDecode(entry, raw))
      entry = bpe_like::EncodeLike(raw, old);
    else if (zlib_like::IsZlib(entry) && zlib_like::IsZlib(old))
      if (const Bytes unpacked = svrfmt::Unpack(entry); !unpacked.empty()) entry = zlib_like::Encode(unpacked);
    const std::string what = a.group + " / " + a.name;
    if (entry.size() > old.size())
      return what + ": " + std::to_string(entry.size()) + " bytes instead of " + std::to_string(old.size()) +
             ". The game finds each entry at its place, so it can't grow: use a simpler picture.";
    if (svrfmt::IsBpe(entry) && svrfmt::IsBpe(old) && svrfmt::Le32(&entry[12]) > svrfmt::Le32(&old[12]))
      return what + ": unpacked, it would be bigger than before";
    const auto to = out.begin() + ptrdiff_t(a.offset);
    std::fill(to, to + ptrdiff_t(a.size), uint8_t(0));
    std::copy(entry.begin(), entry.end(), to);
  }
  return {};
}

// The archive file `current` with the changes, as a new file. Compressed (XCTD) archives are written back with
// stored chunks (no LZX): not yet confirmed in game.
inline std::string Build(const Bytes& current, const std::vector<Change>& changes, Bytes& out) {
  svrfmt::Archive a;
  std::string why;
  if (!svrfmt::ArchiveOpen(current, a, &why)) return why;
  const Bytes plain = a.root.stored;
  const bool packed = a.xcompress;
  // The compressed containers a change sits in, as they were.
  std::map<svrfmt::ArcNode*, Bytes> inside;
  for (const auto& c : changes) {
    if (const std::string e = Apply(a, c); !e.empty()) return e;
    for (size_t at = c.node.find('/'); at != std::string::npos; at = c.node.find('/', at + 1))
      if (svrfmt::ArcNode* n = Find(a, c.node.substr(0, at)); n && n->wrap != svrfmt::ArcWrap::None)
        inside.emplace(n, n->stored);
  }
  a.xcompress = false;
  // svrfmt writes a rebuilt container stored (uncompressed): packed again, then the tree saved again around it.
  Bytes saved = svrfmt::ArchiveSave(a);
  for (int round = 0; round < 8; ++round) {
    bool again = false;
    for (const auto& [n, old] : inside) {
      if (!n->dirty) continue;
      Bytes entry;
      if (zlib_like::IsZlib(old)) entry = zlib_like::Encode(svrfmt::ArchiveData(*n));
      else if (svrfmt::IsBpe(old)) entry = bpe_like::EncodeLike(svrfmt::ArchiveData(*n), old);
      if (entry.empty() || entry == n->stored) continue;
      n->stored = std::move(entry);
      again = true;
    }
    if (!again) break;
    saved = svrfmt::ArchiveSave(a);
  }
  if (!a.root.dirty) {  // (the changes are what is there already)
    out = current;
    return {};
  }
  Bytes placed;
  if (const std::string e = InPlace(plain, saved, placed); !e.empty()) return e;
  out = packed ? svrfmt::XcompressStore(placed, a.xheader) : std::move(placed);
  return {};
}

// ---------------------------------------------------------------- pictures

inline bool LoadImageFile(const fs::path& p, svrfmt::Image& img) {
  Bytes b;
  if (!ReadAll(p, b)) return false;
  if (b.size() >= 4 && !std::memcmp(b.data(), "DDS ", 4)) return svrfmt::DdsDecode(b, img);
  using Microsoft::WRL::ComPtr;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICFormatConverter> convert;
  UINT w = 0, h = 0;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
      FAILED(factory->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame)) || FAILED(factory->CreateFormatConverter(&convert)) ||
      FAILED(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                 WICBitmapPaletteTypeCustom)) ||
      FAILED(convert->GetSize(&w, &h)) || !w || !h || w > 8192 || h > 8192)
    return false;
  img.w = int(w);
  img.h = int(h);
  img.rgba.resize(size_t(w) * h * 4);
  return SUCCEEDED(convert->CopyPixels(nullptr, w * 4, UINT(img.rgba.size()), img.rgba.data()));
}

inline bool SavePng(const fs::path& p, const svrfmt::Image& img) {
  using Microsoft::WRL::ComPtr;
  if (img.w <= 0 || img.h <= 0) return false;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
      FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(p.c_str(), GENERIC_WRITE)) ||
      FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
      FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
      FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
      FAILED(frame->SetSize(UINT(img.w), UINT(img.h))))
    return false;
  std::vector<uint8_t> bgra = img.rgba;  // PNG's WIC encoder takes BGRA
  for (size_t i = 0; i + 3 < bgra.size(); i += 4) std::swap(bgra[i], bgra[i + 2]);
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  return SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat32bppBGRA &&
         SUCCEEDED(frame->WritePixels(UINT(img.h), UINT(img.w * 4), UINT(bgra.size()), bgra.data())) &&
         SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

// A picture file made into a DDS of exactly the original's size, format and mip count (its header kept).
inline std::string MakeDds(const Bytes& orig, const fs::path& file, Bytes& out) {
  svrfmt::DdsInfo info;
  if (!svrfmt::DdsInfoOf(orig, info)) return "this texture format is not handled yet";
  if (svrfmt::Le32(&orig[112])) return "cube and volume textures are not handled yet";
  Bytes given;
  svrfmt::DdsInfo gi;
  if (ReadAll(file, given) && svrfmt::DdsInfoOf(given, gi) && given.size() == orig.size() && gi.w == info.w &&
      gi.h == info.h && gi.format == info.format && gi.mips == info.mips) {
    out = std::move(given);
    return {};
  }
  svrfmt::Image img;
  if (!LoadImageFile(file, img)) return "can't read this picture (PNG, JPG, BMP or DDS)";
  if (img.w != info.w || img.h != info.h) img = svrfmt::Resize(img, info.w, info.h);
  const Bytes made = svrfmt::DdsEncode(img, info.format, info.mips > 1);
  out = orig;
  const size_t n = std::min(orig.size() - 128, made.size() - 128);
  std::copy(made.begin() + 128, made.begin() + ptrdiff_t(128 + n), out.begin() + 128);
  return {};
}

// ---------------------------------------------------------------- zip (the .svrmod)

using Files = std::map<std::string, Bytes>;

inline uint32_t Crc32(const Bytes& b) {
  static const auto table = [] {
    std::vector<uint32_t> t(256);
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  uint32_t c = 0xFFFFFFFFu;
  for (const uint8_t x : b) c = table[(c ^ x) & 255] ^ (c >> 8);
  return ~c;
}

inline void Le16Put(Bytes& b, uint32_t v) {
  b.push_back(uint8_t(v));
  b.push_back(uint8_t(v >> 8));
}

// Entries stored (no compression).
inline Bytes ZipWrite(const Files& files) {
  Bytes out, dir;
  for (const auto& [name, data] : files) {
    const uint32_t at = uint32_t(out.size()), crc = Crc32(data), n = uint32_t(data.size());
    svrfmt::AppLe32(out, 0x04034B50);
    for (const uint32_t v : {20u, 0x800u, 0u, 0u, 0x21u}) Le16Put(out, v);  // version, UTF-8, stored, time, date
    svrfmt::AppLe32(out, crc);
    svrfmt::AppLe32(out, n);
    svrfmt::AppLe32(out, n);
    Le16Put(out, uint32_t(name.size()));
    Le16Put(out, 0);
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), data.begin(), data.end());
    svrfmt::AppLe32(dir, 0x02014B50);
    for (const uint32_t v : {20u, 20u, 0x800u, 0u, 0u, 0x21u}) Le16Put(dir, v);
    svrfmt::AppLe32(dir, crc);
    svrfmt::AppLe32(dir, n);
    svrfmt::AppLe32(dir, n);
    Le16Put(dir, uint32_t(name.size()));
    for (int i = 0; i < 4; ++i) Le16Put(dir, 0);  // extra, comment, disk, internal attributes
    svrfmt::AppLe32(dir, 0);                      // external attributes
    svrfmt::AppLe32(dir, at);
    dir.insert(dir.end(), name.begin(), name.end());
  }
  const uint32_t dir_at = uint32_t(out.size()), dir_size = uint32_t(dir.size());
  out.insert(out.end(), dir.begin(), dir.end());
  svrfmt::AppLe32(out, 0x06054B50);
  for (const uint32_t v : {0u, 0u, uint32_t(files.size()), uint32_t(files.size())}) Le16Put(out, v);
  svrfmt::AppLe32(out, dir_size);
  svrfmt::AppLe32(out, dir_at);
  Le16Put(out, 0);
  return out;
}

// Stored or deflated entries (a mod zipped again by hand).
inline bool ZipRead(const Bytes& z, Files& files) {
  constexpr size_t kMax = 256u << 20;
  if (z.size() < 22) return false;
  size_t end = z.size() - 22;
  const size_t lowest = z.size() > 22 + 65535 ? z.size() - 22 - 65535 : 0;
  while (svrfmt::Le32(&z[end]) != 0x06054B50) {
    if (end == lowest) return false;
    --end;
  }
  const uint32_t count = svrfmt::Le16(&z[end + 10]);
  size_t p = svrfmt::Le32(&z[end + 16]), total = 0;
  for (uint32_t i = 0; i < count; ++i) {
    if (p + 46 > z.size() || svrfmt::Le32(&z[p]) != 0x02014B50) return false;
    const uint16_t method = svrfmt::Le16(&z[p + 10]), nlen = svrfmt::Le16(&z[p + 28]);
    const size_t packed = svrfmt::Le32(&z[p + 20]), size = svrfmt::Le32(&z[p + 24]), local = svrfmt::Le32(&z[p + 42]);
    if (p + 46 + nlen > z.size() || local + 30 > z.size()) return false;
    const std::string name(reinterpret_cast<const char*>(&z[p + 46]), nlen);
    p += 46 + size_t(nlen) + svrfmt::Le16(&z[p + 30]) + svrfmt::Le16(&z[p + 32]);
    const size_t data = local + 30 + svrfmt::Le16(&z[local + 26]) + svrfmt::Le16(&z[local + 28]);
    total += size;
    if (data + packed > z.size() || total > kMax) return false;
    Bytes b;
    if (method == 0 && packed == size) {
      b.assign(z.begin() + ptrdiff_t(data), z.begin() + ptrdiff_t(data + packed));
    } else if (method != 8 || !Inflater::Inflate(z.data() + data, packed, b) || b.size() != size) {
      return false;
    }
    files[name] = std::move(b);
  }
  return true;
}

// ---------------------------------------------------------------- the mod file

// A whole file of the author's own put in the mods folder (a video).
struct WholeFile {
  std::string path;  // "movies/titantron/ent_0139_0_0.bk2"
  Bytes data;
};

struct Mod {
  std::string id, name, author, version;
  std::vector<Change> changes;
  std::vector<WholeFile> files;
};

// Only an archive under pac/: nothing outside the mods folder can be written.
inline bool SafePac(const std::string& p) {
  if (p.size() < 9 || p.compare(0, 4, "pac/") != 0 || _stricmp(p.c_str() + p.size() - 4, ".pac") != 0) return false;
  if (p.find("..") != std::string::npos || p.find("//") != std::string::npos) return false;
  return p.find_first_of(":\\*?\"<>|") == std::string::npos;
}

// Only a video under movies/.
inline bool SafeFile(const std::string& p) {
  if (p.size() < 12 || p.compare(0, 7, "movies/") != 0 || _stricmp(p.c_str() + p.size() - 4, ".bk2") != 0) return false;
  if (p.find("..") != std::string::npos || p.find("//") != std::string::npos) return false;
  return p.find_first_of(":\\*?\"<>|") == std::string::npos;
}

inline std::string OneLine(std::string s) {
  for (char& c : s)
    if (c == '\r' || c == '\n' || c == '|') c = ' ';
  return s;
}

inline Bytes WriteMod(const Mod& m) {
  Files files;
  std::string text = "game=wwe2k15\ntype=patch\nid=" + OneLine(m.id) + "\nname=" + OneLine(m.name) +
                     "\nauthor=" + OneLine(m.author) + "\nversion=" + OneLine(m.version) + "\n";
  for (size_t i = 0; i < m.changes.size(); ++i) {
    const Change& c = m.changes[i];
    const std::string file = "changes/" + std::to_string(i) + ".bin";
    // change=file|pac|node|picture|label (the label last: it is the only free text)
    text += "change=" + file + "|" + c.pac + "|" + c.node + "|" + std::to_string(c.picture) + "|" + c.label + "\n";
    files[file] = c.data;
  }
  for (size_t i = 0; i < m.files.size(); ++i) {
    const std::string file = "files/" + std::to_string(i) + ".bin";
    text += "file=" + file + "|" + m.files[i].path + "\n";  // file=data|where it goes
    files[file] = m.files[i].data;
  }
  files["manifest.txt"] = Bytes(text.begin(), text.end());
  return ZipWrite(files);
}

inline std::string ReadMod(const Bytes& zip, Mod& m) {
  Files files;
  if (!ZipRead(zip, files) || !files.count("manifest.txt")) return "not a mod file";
  const Bytes& mf = files["manifest.txt"];
  const std::string text(mf.begin(), mf.end());
  std::string game, type;
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "game") game = v;
    else if (k == "type") type = v;
    else if (k == "id") m.id = v;
    else if (k == "name") m.name = v;
    else if (k == "author") m.author = v;
    else if (k == "version") m.version = v;
    else if (k == "file") {
      const size_t bar = v.find('|');
      if (bar == std::string::npos) return "damaged mod file";
      const std::string from = v.substr(0, bar), to = v.substr(bar + 1);
      if (!SafeFile(to) || !files.count(from)) return "damaged mod file";
      m.files.push_back({to, files[from]});
    }
    else if (k == "change") {
      std::string part[4];
      size_t p = 0;
      for (auto& s : part) {
        const size_t bar = v.find('|', p);
        if (bar == std::string::npos) return "damaged mod file";
        s = v.substr(p, bar - p);
        p = bar + 1;
      }
      Change c;
      c.pac = part[1];
      c.node = part[2];
      c.picture = std::atoi(part[3].c_str());
      c.label = v.substr(p);
      if (!SafePac(c.pac) || !files.count(part[0])) return "damaged mod file";
      c.data = files[part[0]];
      m.changes.push_back(std::move(c));
    }
  }
  if (game != "wwe2k15" || type != "patch") return "this mod is not for this game";
  return m.changes.empty() && m.files.empty() ? "empty mod" : "";
}

// The archive a change starts from: the one already in mods, else the game's.
inline fs::path Current(const fs::path& game, const fs::path& mods, const std::string& pac) {
  std::error_code ec;
  const fs::path modded = mods / FromU8(pac);
  return fs::is_regular_file(modded, ec) ? modded : game / FromU8(pac);
}

}  // namespace mm
