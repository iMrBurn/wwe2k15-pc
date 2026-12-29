// Offline check of the Mod Maker's archive code (src/modmaker) and of the launcher's .svrmod install against a
// real game folder, which is only read. Everything written goes under <work>.
//   modmaker_check <game> <work> [pac/... to check in depth]...
//   modmaker_check --ps2 <PS2 disc or folder>        (its superstars and the first one's pictures)
//   modmaker_check --survey <folder or .iso>         (another game, nothing written)
//   modmaker_check <game> <work> --sheet pac/... first count   (contact sheet PNG of its big pictures)
//   modmaker_check <game> <work> --media 139         (a superstar's media: change, install, switch off)
//   modmaker_check <game> <work> --list pac/...      (a survey of one archive)
//   modmaker_check <game> <work> --dump pac/... 3/0  (one entry's bytes, unpacked)
// Build (from the repo's root, output anywhere outside it; <sdk> = the ReXGlue SDK's sources):
//   clang-cl /std:c++20 /EHsc /O2 /MD /Zc:char8_t- /utf-8 /DSVRFMT_INFLATE /I <sdk>\thirdparty\libmspack\cabextract\mspack
//     port\tools\dev\modmaker_check.cpp port\src\modmaker\svrfmt\{archive,pac,texture,xcompress}.cpp
//     <sdk>\thirdparty\libmspack\cabextract\mspack\lzxd.c ole32.lib windowscodecs.lib d3d11.lib d3dcompiler.lib
#include "../../src/launcher/mods.h"
#include "../../src/modmaker/doctor.h"
#include "../../src/modmaker/gpu_dds.h"
#include "../../src/modmaker/media.h"
#include "../../src/modmaker/ps2_disc.h"
#include "../../src/modmaker/mod_core.h"
#include "../../src/modmaker/source.h"

#include <cstdio>
#include <functional>

namespace fs = std::filesystem;
using svrfmt::Bytes;

int g_failed = 0;
const fs::path* g_samples = nullptr;

bool Check(bool ok, const std::string& what) {
  if (!ok) {
    ++g_failed;
    std::printf("FAIL %s\n", what.c_str());
  }
  return ok;
}

struct Tally {
  size_t nodes = 0, containers = 0, dds = 0, dds_ok = 0, bundles = 0, pictures = 0, bpe = 0, zlib = 0, broken = 0;
  std::map<std::string, size_t> unread;  // texture formats not decoded
  size_t game_zlib = 0, our_zlib = 0;    // bytes of the ZLIB entries: the game's and packed again by us
};

struct Picture {  // something the Mod Maker could replace
  std::string node, label;
  int index = -1;  // picture of a bundle; -1: the entry
  Bytes dds;
  bool bpe = false;
};

void Texture(const Bytes& dds, const std::string& node, const std::string& label, int index, bool bpe, Tally& t,
             std::vector<Picture>* out) {
  ++t.dds;
  svrfmt::Image img;
  svrfmt::DdsInfo info;
  if (svrfmt::DdsInfoOf(dds, info) && svrfmt::DdsDecode(dds, img) && img.w == info.w && img.h == info.h) {
    ++t.dds_ok;
    if (out && info.w >= 16 && info.h >= 16 && info.format != svrfmt::DxtFormat::kUnknown)
      out->push_back({node, label, index, dds, bpe});
  } else {
    char text[64];
    const char* cc = dds.size() >= 128 ? reinterpret_cast<const char*>(&dds[84]) : "????";
    std::snprintf(text, sizeof(text), "%.4s %ux%u", cc[0] ? cc : "raw", dds.size() >= 128 ? svrfmt::Le32(&dds[16]) : 0,
                  dds.size() >= 128 ? svrfmt::Le32(&dds[12]) : 0);
    ++t.unread[text];
  }
}

void Walk(svrfmt::ArcNode& n, const std::string& path, int depth, Tally& t, std::vector<Picture>* out) {
  ++t.nodes;
  if (n.wrap == svrfmt::ArcWrap::Bpe) ++t.bpe;
  if (n.wrap == svrfmt::ArcWrap::Zlib) {
    ++t.zlib;
    const Bytes raw = svrfmt::ArchiveData(n), ours = zlib_like::Encode(raw);
    Check(!raw.empty() && svrfmt::Unpack(ours) == raw, "our ZLIB entry unpacks to the same bytes (" + path + ")");
    t.game_zlib += n.stored.size();
    t.our_zlib += ours.size();
    if (g_samples && ours.size() > 16) {  // for a check with another zlib
      mm::WriteAll(*g_samples / (std::to_string(t.zlib) + ".zlib"), Bytes(ours.begin() + 16, ours.end()));
      mm::WriteAll(*g_samples / (std::to_string(t.zlib) + ".raw"), raw);
      if (t.zlib >= 40) g_samples = nullptr;
    }
  }
  if (depth < 6 && (n.parsed || svrfmt::ArchiveExpand(n))) {
    ++t.containers;
    for (size_t i = 0; i < n.kids.size(); ++i)
      Walk(n.kids[i], path.empty() ? std::to_string(i) : path + "/" + std::to_string(i), depth + 1, t, out);
    return;
  }
  const std::string kind = svrfmt::ArchiveKindOf(n);
  if (kind != "DDS" && kind != "textures") return;
  const Bytes raw = svrfmt::ArchiveData(n);
  const bool bpe = svrfmt::IsBpe(n.stored);
  if (kind == "DDS") {
    Texture(raw, path, mm::Label(n), -1, bpe, t, out);
    return;
  }
  ++t.bundles;
  std::vector<svrfmt::BundleTexture> texs;
  if (!svrfmt::BundleRead(raw, texs)) {
    ++t.broken;
    return;
  }
  for (size_t i = 0; i < texs.size(); ++i) {
    ++t.pictures;
    Texture(texs[i].data, path, mm::Label(n), int(i), bpe, t, out);
  }
}

// The picture turned upside down, as a PNG-less "author's file": a DDS re-encoded from the changed image.
bool Changed(const Picture& p, const fs::path& work, Bytes& out) {
  svrfmt::Image img;
  if (!svrfmt::DdsDecode(p.dds, img)) return false;
  svrfmt::Image flipped = img;
  for (int y = 0; y < img.h; ++y)
    std::copy_n(&img.rgba[size_t(img.h - 1 - y) * img.w * 4], size_t(img.w) * 4, &flipped.rgba[size_t(y) * img.w * 4]);
  svrfmt::DdsInfo info;
  svrfmt::DdsInfoOf(p.dds, info);
  const fs::path file = work / L"picture.dds";
  if (!mm::WriteAll(file, svrfmt::DdsEncode(flipped, info.format, info.mips > 1))) return false;
  const std::string why = mm::MakeDds(p.dds, file, out);
  return Check(why.empty(), "MakeDds " + p.label + ": " + why) &&
         Check(out.size() == p.dds.size(), "MakeDds kept the size of " + p.label);
}

// Every leaf's bytes by node path, to see what a rebuild touched.
void Leaves(svrfmt::ArcNode& n, const std::string& path, int depth, std::map<std::string, Bytes>& out) {
  if (depth < 6 && (n.parsed || svrfmt::ArchiveExpand(n))) {
    for (size_t i = 0; i < n.kids.size(); ++i)
      Leaves(n.kids[i], path.empty() ? std::to_string(i) : path + "/" + std::to_string(i), depth + 1, out);
    return;
  }
  out[path] = svrfmt::ArchiveData(n);
}

void Deep(const fs::path& game, const fs::path& work, const std::string& pac) {
  std::printf("\n== %s\n", pac.c_str());
  Bytes file;
  if (!Check(mm::ReadAll(game / mm::FromU8(pac), file), "read " + pac)) return;
  svrfmt::Archive a;
  std::string why;
  if (!Check(svrfmt::ArchiveOpen(file, a, &why), "open " + pac + ": " + why)) return;
  const Bytes plain = a.root.stored;
  std::printf("%s, %zu bytes%s\n", a.format.c_str(), file.size(), a.xcompress ? " (xcompressed)" : "");
  Tally t;
  std::vector<Picture> pictures;
  const fs::path samples = work / L"zlib";
  if (pac == "pac/menu/menu.pac") g_samples = &samples;
  Walk(a.root, "", 0, t, &pictures);
  g_samples = nullptr;
  std::printf("%zu nodes, %zu containers, %zu BPE, %zu ZLIB, %zu textures decoded of %zu (%zu lists, %zu unreadable)\n",
              t.nodes, t.containers, t.bpe, t.zlib, t.dds_ok, t.dds, t.bundles, t.broken);
  for (const auto& [format, count] : t.unread) std::printf("  not decoded: %s x%zu\n", format.c_str(), count);
  if (t.zlib) std::printf("ZLIB entries: %zu bytes in the game, %zu packed by us\n", t.game_zlib, t.our_zlib);

  // Nothing changed -> the same file.
  Bytes same;
  Check(mm::Build(file, {}, same).empty() && same == file, "no change keeps the file");
  if (a.xcompress) {
    Bytes back;
    const Bytes stored = svrfmt::XcompressStore(plain, a.xheader);
    Check(svrfmt::XcompressDecode(stored, back, &why) && back == plain, "stored chunks decode back: " + why);
    std::printf("stored form: %zu bytes (original %zu)\n", stored.size(), file.size());
  }
  if (pictures.empty()) {
    std::printf("no replaceable picture\n");
    return;
  }

  // The first pictures that fit (a BPE entry may refuse to grow), at most 3, as one mod.
  std::map<std::string, Bytes> before;
  Leaves(a.root, "", 0, before);
  std::vector<mm::Change> changes;
  size_t tried = 0, refused = 0;
  std::string refusal;
  for (const Picture& p : pictures) {
    if (changes.size() >= 3 || tried >= 40) break;
    if (std::any_of(changes.begin(), changes.end(), [&](const mm::Change& c) { return c.node == p.node; })) continue;
    mm::Change c{pac, p.node, p.label, p.index, {}};
    if (!Changed(p, work, c.data) || c.data == p.dds) continue;
    ++tried;
    std::vector<mm::Change> attempt = changes;
    attempt.push_back(c);
    Bytes out;
    if (const std::string e = mm::Build(file, attempt, out); !e.empty()) {
      ++refused;
      refusal = e;
      continue;
    }
    changes = std::move(attempt);
  }
  std::printf("changes: %zu accepted, %zu refused of %zu tried%s%s\n", changes.size(), refused, tried,
              refused ? " - last: " : "", refusal.c_str());
  if (!Check(!changes.empty(), "at least one picture can be replaced in " + pac)) return;

  // The mod file and back.
  const mm::Mod mod{"check", "Check", "check", "1.0", changes, {}};
  const Bytes zip = mm::WriteMod(mod);
  mm::Mod read;
  const std::string e = mm::ReadMod(zip, read);
  Check(e.empty(), "ReadMod: " + e);
  bool equal = read.changes.size() == changes.size() && read.id == mod.id && read.name == mod.name;
  for (size_t i = 0; equal && i < changes.size(); ++i) {
    const auto &x = changes[i], &y = read.changes[i];
    equal = x.pac == y.pac && x.node == y.node && x.label == y.label && x.picture == y.picture && x.data == y.data;
  }
  Check(equal, "the .svrmod reads back as written");

  // Installed and built by the launcher's code into <work>\mods, then read again.
  const fs::path mods = work / L"mods", svrmod = work / L"check.svrmod", target = mods / mm::FromU8(pac);
  std::error_code ec;
  fs::remove_all(mods, ec);
  mm::WriteAll(svrmod, zip);
  std::string name;
  const std::string add = svrmods::Add(mods, svrmod, name);
  Check(add.empty(), "Add: " + add);
  for (const auto& p : svrmods::Deploy(game, mods)) Check(false, "Deploy: " + p.text + " " + p.detail);
  Bytes built;
  if (!Check(mm::ReadAll(target, built), "Deploy wrote " + pac)) return;
  svrfmt::Archive b;
  if (!Check(svrfmt::ArchiveOpen(built, b, &why), "open the built archive: " + why)) return;
  Check(b.xcompress == a.xcompress, "same wrapping");
  Check(b.root.stored.size() == plain.size(), "same unpacked size");
  std::vector<svrfmt::EpacRow> was, now;
  if (Check(svrfmt::EpacTable(plain, plain.size(), was) && svrfmt::EpacTable(b.root.stored, plain.size(), now) &&
                was.size() == now.size(),
            "tables read")) {
    bool placed = true;
    for (size_t i = 0; i < was.size(); ++i)
      placed = placed && was[i].offset == now[i].offset && was[i].size == now[i].size && was[i].name == now[i].name;
    Check(placed, "every top-level entry kept its place and size");
  }
  std::map<std::string, Bytes> after;
  Leaves(b.root, "", 0, after);
  Check(after.size() == before.size(), "same entries: " + std::to_string(before.size()) + " then " +
                                           std::to_string(after.size()));
  size_t differ = 0;
  for (const auto& [path, data] : before)
    if (after[path] != data) {
      ++differ;
      Check(std::any_of(changes.begin(), changes.end(), [&](const mm::Change& c) { return c.node == path; }),
            "only the changed entries differ (node " + path + ")");
    }
  Check(differ == changes.size(), "every change is there: " + std::to_string(differ));
  for (const auto& c : changes) {
    const svrfmt::ArcNode* n = mm::Find(b, c.node);
    if (!Check(n != nullptr, "find " + c.node)) continue;
    Bytes got = svrfmt::ArchiveData(*n);
    if (c.picture >= 0) {
      std::vector<svrfmt::BundleTexture> texs;
      got.clear();
      if (svrfmt::BundleRead(svrfmt::ArchiveData(*n), texs) && size_t(c.picture) < texs.size())
        got = texs[size_t(c.picture)].data;
    }
    Check(got == c.data, "the new picture is in " + c.label);
  }

  // Switched off: the archive is taken back.
  for (const auto& info : svrmods::List(mods)) svrmods::SetOn(info, false);
  svrmods::Deploy(game, mods);
  Check(!fs::exists(target, ec), "switching the mod off removes the built archive");
  fs::remove_all(mods, ec);
  fs::remove(svrmod, ec);
  fs::remove(work / L"picture.dds", ec);
}

// A busy picture with a transparent surround: the hard case for the "may not grow" rule.
svrfmt::Image Test(int w, int h, bool noisy) {
  svrfmt::Image img;
  img.w = w;
  img.h = h;
  img.rgba.assign(size_t(w) * h * 4, 0);
  uint32_t r = 12345;
  for (int y = h / 8; y < h; ++y)
    for (int x = w / 8; x < w - w / 8; ++x) {
      uint8_t* p = &img.rgba[(size_t(y) * w + x) * 4];
      r = r * 1103515245 + 12345;
      p[0] = uint8_t(noisy ? r >> 16 : x * 255 / w);
      p[1] = uint8_t(noisy ? r >> 8 : y * 255 / h);
      p[2] = uint8_t(noisy ? r >> 24 : 128);
      p[3] = 255;
    }
  return img;
}

void MediaCheck(const fs::path& game, const fs::path& work, int number) {
  const fs::path mods = work / L"mods";
  std::error_code ec;
  fs::remove_all(mods, ec);
  const auto roster = media::Roster(game);
  std::printf("%zu names\n", roster.size());
  std::string name;
  for (const auto& s : roster)
    if (s.number == number) name = s.name;
  std::printf("number %d: %s\n", number, name.c_str());
  Check(!name.empty(), "the superstar has a name");

  mm::Mod m{"media-check", "Media check", "check", "1.0", {}, {}};
  auto report = [&](const char* what, const media::Result& r) {
    std::printf("%-22s %d changed, %d made simpler %s\n", what, r.done, r.simplified, r.error.c_str());
    Check(r.done > 0, what);
  };
  for (const bool noisy : {false, true}) {
    std::printf("-- %s picture\n", noisy ? "noisy" : "smooth");
    for (int i = 0; i < 3; ++i)
      report(media::kPortraits[i], media::SetPortrait(game, mods, number, i, Test(600, 800, noisy), m.changes));
    report("grid icon", media::SetIcon(game, mods, number, Test(200, 200, noisy), m.changes));
    media::Pac audience = media::Open(game, mods, "pac/audience.pac");
    const auto signs = media::Signs(audience, number);
    std::printf("%zu signs\n", signs.size());
    for (const auto& [id, node] : signs)
      report(("sign " + std::to_string(id)).c_str(),
             media::SetSign(game, mods, node, Test(128, 128, noisy), m.changes));
  }

  std::printf("-- screens\n");
  report("menu superstar", media::SetNamed(game, mods, "pac/menu/MnLayHD.pac", "EM00", "the_rock01",
                                           Test(600, 900, false), m.changes));
  report("show logo", media::SetNamed(game, mods, "pac/menu/MnLayHD.pac", "UMTX", "brandlogo_ECW",
                                      Test(300, 150, false), m.changes));

  report("cage", media::SetNamed(game, mods, "pac/bg/bgEtc.pac", "CAGE", "cage_ami", Test(256, 256, false),
                                 m.changes));

  const auto videos = media::Videos(game, number);
  std::printf("%zu videos\n", videos.size());
  if (Check(!videos.empty(), "a video")) {
    Bytes video;
    media::VideoInfo v;
    Check(mm::ReadAll(game / mm::FromU8(videos[0]), video) && media::ReadVideo(video, v), "video header");
    std::printf("video %u x %u, %u frames\n", v.width, v.height, v.frames);
    m.files.push_back({videos[0], video});
  }

  const Bytes zip = mm::WriteMod(m);
  std::printf("mod: %zu changes, %zu files, %zu bytes\n", m.changes.size(), m.files.size(), zip.size());
  mm::Mod back;
  const std::string e = mm::ReadMod(zip, back);
  Check(e.empty() && back.changes.size() == m.changes.size() && back.files.size() == m.files.size(), "reads back " + e);
  mm::WriteAll(work / L"media.svrmod", zip);
  std::string added;
  Check(svrmods::Add(mods, work / L"media.svrmod", added).empty(), "Add");
  for (const auto& p : svrmods::Deploy(game, mods)) Check(false, "Deploy: " + p.text + " " + p.detail);
  std::printf("%zu archives and files written\n", svrmods::ReadDeployed(mods).size());
  for (const auto& c : m.changes) {
    media::Pac p = media::Open(game, mods, c.pac);
    Bytes got = media::NodeData(p, c.node);
    if (c.picture >= 0) {
      std::vector<svrfmt::BundleTexture> texs;
      const bool read = svrfmt::BundleRead(got, texs) && size_t(c.picture) < texs.size();
      got = read ? texs[size_t(c.picture)].data : Bytes{};
    }
    Check(got == c.data, "installed: " + c.pac + " " + c.label);
  }
  for (const auto& f : m.files) {
    Bytes got;
    Check(mm::ReadAll(mods / mm::FromU8(f.path), got) && got == f.data, "installed: " + f.path);
  }
  for (const auto& f : doctor::Check(game, mods)) Check(false, "doctor: kind " + std::to_string(int(f.kind)) + " " + f.mod + " " + f.what + " " + f.detail);
  Check(svrmods::Add(mods, work / L"media.svrmod", added).empty(), "Add again");
  for (const auto& info : svrmods::List(mods)) svrmods::SetOn(info, false);
  svrmods::Deploy(game, mods);
  size_t left = 0;
  for (fs::recursive_directory_iterator it(mods, ec), end; !ec && it != end; it.increment(ec))
    left += it->is_regular_file(ec) && it->path().extension() != L".svrmod" && it->path().filename() != L"disabled" &&
            it->path().filename() != L"deployed.txt";
  Check(left == 0, "switching the mod off removes everything built");
  fs::remove_all(mods, ec);
  fs::remove(work / L"media.svrmod", ec);
}

// What the readers make of another game (--survey <folder or .iso>): its file kinds, its archives, and a sample of
// their pictures, models and motions. Nothing is written.
int Survey(const fs::path& from) {
  Microsoft::WRL::ComPtr<ID3D11Device> device;  // (the software one: no window, no graphics card needed)
  D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
  mm::Source source;
  if (!source.Open(from)) {
    std::printf("cannot read it\n");
    return 1;
  }
  std::printf("console %s, title %08X %s\n",
              source.console() == mm::Source::Console::k360   ? "Xbox 360"
              : source.console() == mm::Source::Console::kPs2 ? "PS2"
                                                              : "?",
              source.Title(), source.Ps2Serial().c_str());
  std::map<std::string, size_t> exts, magics, opened, kinds;
  std::vector<const mm::Source::File*> pacs;
  for (const auto& f : source.files()) {
    const size_t dot = f.path.rfind('.'), slash = f.path.rfind('/');
    std::string ext = dot == std::string::npos || (slash != std::string::npos && dot < slash) ? "" : f.path.substr(dot);
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    ++exts[ext];
    if (ext == ".pac") pacs.push_back(&f);
  }
  std::printf("%zu files:", source.files().size());
  std::vector<std::pair<size_t, std::string>> top;
  for (const auto& [e, n] : exts) top.push_back({n, e});
  std::sort(top.rbegin(), top.rend());
  for (size_t i = 0; i < top.size() && i < 14; ++i) std::printf(" %s:%zu", top[i].second.c_str(), top[i].first);
  std::printf("\n");

  const size_t step = std::max<size_t>(1, pacs.size() / 160);  // a sample spread over all of them
  size_t tried = 0, ok = 0, tex = 0, tex_ok = 0;
  std::map<std::string, size_t> undecoded;
  std::vector<std::string> refused;
  for (size_t i = 0; i < pacs.size(); i += step) {
    Bytes file;
    if (!source.Read(*pacs[i], file, 80u << 20) || file.size() < 8) continue;
    ++tried;
    std::string magic;
    for (int k = 0; k < 4; ++k) {
      char h[4];
      if (file[k] >= 33 && file[k] < 127) magic += char(file[k]);
      else std::snprintf(h, sizeof(h), "%02X", file[k]), magic += h;
    }
    ++magics[magic];
    svrfmt::Archive a;
    std::string why;
    if (!svrfmt::ArchiveOpen(file, a, &why)) {
      if (refused.size() < 4) refused.push_back(pacs[i]->path + " [" + magic + "] " + why);
      continue;
    }
    ++ok;
    ++opened[a.format];
    size_t budget = 250;  // nodes looked into per archive
    std::function<void(svrfmt::ArcNode&, int)> walk = [&](svrfmt::ArcNode& n, int depth) {
      for (auto& k : n.kids) {
        if (!budget) return;
        --budget;
        if (depth < 4 && (k.parsed || svrfmt::ArchiveExpand(k))) {
          walk(k, depth + 1);
          continue;
        }
        const std::string kind = svrfmt::ArchiveKindOf(k);
        ++kinds[kind];
        if (kind != "DDS" && kind != "textures") continue;
        const Bytes raw = svrfmt::ArchiveData(k);
        std::vector<Bytes> list;
        std::vector<svrfmt::BundleTexture> bundle;
        if (kind == "DDS") list.push_back(raw);
        else if (svrfmt::BundleRead(raw, bundle))
          for (auto& t : bundle) list.push_back(std::move(t.data));
        for (size_t x = 0; x < list.size() && x < 4; ++x) {
          svrfmt::Image img;
          ++tex;
          if (svrfmt::DdsDecode(list[x], img) || gpu_dds::Decode(device.Get(), list[x], img)) {
            ++tex_ok;
          } else if (list[x].size() >= 148 && !std::memcmp(list[x].data(), "DDS ", 4)) {
            const std::string cc(reinterpret_cast<const char*>(&list[x][84]), 4);
            ++undecoded[cc == "DX10" ? "DX10 " + std::to_string(svrfmt::Le32(&list[x][128])) : cc];
          } else {
            char h[24];
            std::snprintf(h, sizeof(h), "not DDS %08X", list[x].size() >= 4 ? svrfmt::Be32(list[x].data()) : 0u);
            ++undecoded[h];
          }
        }
      }
    };
    walk(a.root, 0);
  }
  std::printf("%zu .pac; sample: %zu of %zu opened; textures decoded %zu of %zu\n", pacs.size(), ok, tried, tex_ok, tex);
  for (const auto& [m, n] : undecoded) std::printf("  not decoded: %s x%zu\n", m.c_str(), n);
  std::printf("first bytes:");
  for (const auto& [m, n] : magics) std::printf(" %s:%zu", m.c_str(), n);
  std::printf("\nformats:");
  for (const auto& [m, n] : opened) std::printf(" [%s]:%zu", m.c_str(), n);
  std::printf("\nentries:");
  for (const auto& [m, n] : kinds) std::printf(" %s:%zu", m.c_str(), n);
  std::printf("\n");
  for (const auto& r : refused) std::printf("  refused: %s\n", r.c_str());
  return 0;
}

// Contact sheets of an archive's big pictures (from top entry `first`, `count` of them), to tell what is where. One
// row per top entry: its pictures of 256 pixels wide or more, at most 8. The node, name and size are printed.
int Sheet(const fs::path& game, const fs::path& work, const std::wstring& pac, int first, int count) {
  media::Pac p = media::Open(game, fs::path(), mm::U8(fs::path(pac)));
  if (!p) return 1;
  constexpr int kCell = 160, kAcross = 8;
  svrfmt::Image sheet;
  sheet.w = kCell * kAcross;
  int row = 0;
  auto& top = p.archive->root.kids;
  for (int i = first; i < first + count && i < int(top.size()); ++i) {
    std::vector<std::pair<std::string, svrfmt::Image>> found;
    std::function<void(svrfmt::ArcNode&, const std::string&, int)> walk = [&](svrfmt::ArcNode& n,
                                                                             const std::string& path, int depth) {
      if (found.size() >= kAcross) return;
      if (depth < 5 && (n.parsed || svrfmt::ArchiveExpand(n))) {
        for (size_t k = 0; k < n.kids.size(); ++k) walk(n.kids[k], path + "/" + std::to_string(k), depth + 1);
        return;
      }
      const std::string kind = svrfmt::ArchiveKindOf(n);
      const Bytes raw = svrfmt::ArchiveData(n);
      std::vector<std::pair<std::string, Bytes>> list;
      std::vector<svrfmt::BundleTexture> texs;
      if (kind == "textures" && svrfmt::BundleRead(raw, texs))
        for (size_t x = 0; x < texs.size(); ++x) list.push_back({path + "#" + std::to_string(x) + " " + texs[x].name, texs[x].data});
      else
        list.push_back({path, raw});
      for (auto& [what, data] : list) {
        svrfmt::Image img;
        if (found.size() >= kAcross || (!svrfmt::DdsDecode(data, img) && !media::TgaDecode(data, img)) || img.w < 256)
          continue;
        found.push_back({what + " " + std::to_string(img.w) + "x" + std::to_string(img.h), std::move(img)});
      }
    };
    walk(top[size_t(i)], std::to_string(i), 0);
    if (found.empty()) continue;
    std::printf("row %d  %s:", row, mm::Label(top[size_t(i)]).c_str());
    sheet.h = (row + 1) * kCell;
    sheet.rgba.resize(size_t(sheet.w) * sheet.h * 4, 0);
    for (size_t k = 0; k < found.size(); ++k) {
      std::printf("  [%zu] %s", k, found[k].first.c_str());
      const svrfmt::Image cell = media::Frame(found[k].second, kCell - 4, kCell - 4, true);
      for (int y = 0; y < cell.h; ++y)
        for (int x = 0; x < cell.w; ++x) {
          const uint8_t* s = &cell.rgba[(size_t(y) * cell.w + x) * 4];
          uint8_t* d = &sheet.rgba[(size_t(row * kCell + 2 + y) * sheet.w + k * kCell + 2 + x) * 4];
          const uint8_t back[3] = {40, 90, 40};
          for (int c = 0; c < 3; ++c) d[c] = uint8_t((s[c] * s[3] + back[c] * (255 - s[3])) / 255);
          d[3] = 255;
        }
    }
    std::printf("\n");
    ++row;
  }
  return row && mm::SavePng(work / (L"sheet_" + fs::path(pac).stem().wstring() + L"_" + std::to_wstring(first) + L".png"),
                            sheet) ? 0 : 1;
}

int Ps2(const fs::path& from) {
  mm::Source source;
  const ps2_star::Ps2Game* game = source.Open(from) ? ps2_star::GameOf(source.Ps2Serial()) : nullptr;
  if (!game) {
    std::printf("not a listed PS2 SmackDown disc\n");
    return 1;
  }
  ps2_star::Game g;
  std::string why;
  if (!g.Open(source, &why)) {
    std::printf("%s\n", why.c_str());
    return 1;
  }
  const auto roster = ps2_star::Roster(g, game->title, ps2_star::Names(source, game->title));
  std::printf("%s: %zu superstars\n", game->name, roster.size());
  for (const auto& s : roster) std::printf("  %s (%zu attires)\n", s.name.c_str(), s.models.size());
  ps2_star::Yobj body;
  std::vector<ps2_star::Yobj> parts;
  std::map<std::string, svrfmt::Image> textures;
  if (!roster.empty() && g.Model(roster[0].models[0], body, parts, textures, &why))
    for (const auto& [name, img] : textures) std::printf("  picture %s %dx%d\n", name.c_str(), img.w, img.h);
  return roster.empty() ? 1 : 0;
}

int wmain(int argc, wchar_t** argv) {
  if (argc == 3 && !wcscmp(argv[1], L"--ps2")) return Ps2(argv[2]);
  if (argc == 3 && !wcscmp(argv[1], L"--survey")) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    return Survey(argv[2]);
  }
  if (argc < 3) return 2;
  setvbuf(stdout, nullptr, _IONBF, 0);
  const fs::path game = fs::absolute(argv[1]), work = fs::absolute(argv[2]);
  if (mm::U8(work).starts_with(mm::U8(game))) return 2;  // never write in the game folder

  std::vector<std::string> pacs;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(game / L"pac", ec), end; !ec && it != end; it.increment(ec))
    if (_wcsicmp(it->path().extension().c_str(), L".pac") == 0)
      pacs.push_back(mm::U8(fs::relative(it->path(), game, ec)));
  std::sort(pacs.begin(), pacs.end());

  if (argc == 7 && !wcscmp(argv[3], L"--sheet")) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    return Sheet(game, work, argv[4], _wtoi(argv[5]), _wtoi(argv[6]));
  }
  if (argc == 5 && !wcscmp(argv[3], L"--media")) {
    MediaCheck(game, work, _wtoi(argv[4]));
    std::printf("\n%d check(s) failed\n", g_failed);
    return g_failed ? 1 : 0;
  }
  if (argc == 6 && !wcscmp(argv[3], L"--dump")) {  // one entry's unpacked bytes, into the work folder
    Bytes file;
    svrfmt::Archive a;
    if (!mm::ReadAll(game / argv[4], file) || !svrfmt::ArchiveOpen(file, a, nullptr)) return 1;
    const std::string node = mm::U8(fs::path(argv[5]));
    const svrfmt::ArcNode* n = mm::Find(a, node);
    std::string name = node;
    std::replace(name.begin(), name.end(), '/', '_');
    return n && mm::WriteAll(work / mm::FromU8(name + ".bin"), svrfmt::ArchiveData(*n)) ? 0 : 1;
  }
  if (argc == 5 && !wcscmp(argv[3], L"--list")) {  // a survey of one archive: entries and picture sizes
    Bytes file;
    svrfmt::Archive a;
    if (!mm::ReadAll(game / argv[4], file) || !svrfmt::ArchiveOpen(file, a, nullptr)) return 1;
    std::function<void(svrfmt::ArcNode&, const std::string&, int)> list = [&](svrfmt::ArcNode& n,
                                                                              const std::string& path, int depth) {
      const bool open = depth < 6 && (n.parsed || svrfmt::ArchiveExpand(n));
      std::string what = open ? std::to_string(n.kids.size()) + " kids" : svrfmt::ArchiveKindOf(n);
      auto size = [](const Bytes& d) {
        svrfmt::DdsInfo i;
        return svrfmt::DdsInfoOf(d, i) ? std::to_string(i.w) + "x" + std::to_string(i.h) : std::string("?");
      };
      if (!open && what == "DDS") what += " " + size(svrfmt::ArchiveData(n));
      std::vector<svrfmt::BundleTexture> texs;
      if (!open && what == "textures" && svrfmt::BundleRead(svrfmt::ArchiveData(n), texs))
        for (const auto& t : texs) what += " " + t.name + ":" + size(t.data);
      std::printf("%s\t%s\t%zu\t%s\n", path.c_str(), mm::Label(n).c_str(), n.stored.size(), what.c_str());
      if (open)
        for (size_t i = 0; i < n.kids.size(); ++i)
          list(n.kids[i], path.empty() ? std::to_string(i) : path + "/" + std::to_string(i), depth + 1);
    };
    list(a.root, "", 0);
    return 0;
  }

  if (argc == 3) {
    // Every archive: opened, its stored form round-tripped.
    size_t opened = 0, packed = 0, epac = 0;
    std::map<std::string, size_t> formats;
    for (const auto& pac : pacs) {
      Bytes file;
      svrfmt::Archive a;
      std::string why;
      if (!Check(mm::ReadAll(game / mm::FromU8(pac), file), "read " + pac)) continue;
      if (!svrfmt::ArchiveOpen(file, a, &why)) {
        std::printf("not opened: %s (%zu bytes, %02x%02x%02x%02x): %s\n", pac.c_str(), file.size(),
                    file.size() > 3 ? file[0] : 0, file.size() > 3 ? file[1] : 0, file.size() > 3 ? file[2] : 0,
                    file.size() > 3 ? file[3] : 0, why.c_str());
        continue;
      }
      ++opened;
      ++formats[a.format];
      if (a.xcompress) {
        ++packed;
        Bytes back;
        const Bytes stored = svrfmt::XcompressStore(a.root.stored, a.xheader);
        Check(svrfmt::XcompressDecode(stored, back, &why) && back == a.root.stored, pac + ": stored chunks: " + why);
      }
      std::vector<svrfmt::EpacRow> rows;
      if (svrfmt::EpacTable(a.root.stored, a.root.stored.size(), rows)) {
        ++epac;
        Bytes placed;
        a.xcompress = false;       // (as Build does)
        svrfmt::ArchiveTouch(a.root);  // the top-level table written again from unchanged entries
        const std::string e = mm::InPlace(a.root.stored, svrfmt::ArchiveSave(a), placed);
        Check(e.empty() && placed == a.root.stored, pac + ": rebuilt unchanged: " + e);
      }
    }
    std::printf("\n%zu archives, %zu opened, %zu xcompressed, %zu with a table the writer takes\n", pacs.size(), opened,
                packed, epac);
    for (const auto& [format, count] : formats) std::printf("  %zu x %s\n", count, format.c_str());
  } else {
    for (int i = 3; i < argc; ++i) Deep(game, work, mm::U8(fs::path(argv[i])));
  }
  std::printf("\n%d check(s) failed\n", g_failed);
  return g_failed ? 1 : 0;
}
