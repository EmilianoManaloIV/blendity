// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <thread>
#include <chrono>
#include <cstdlib>
#include "../src/editor/online_materials.h"
#include "../src/scene/unity_package.h"

namespace {
std::string solid(unsigned side, unsigned height = 0) {
  if (!height) height = side;
  std::vector<uint32_t> pixels(side*height, 0xff442211u);
  return encode_png(pixels.data(), int(side), int(height), int(side));
}

// Build a real, stored ZIP without relying on a test machine's zip tools.
std::string package0843(const std::vector<std::pair<std::string,std::string>> &files) {
  auto le = [](size_t v, int n = 2) {
    std::string s;
    while (n--) { s += char(v & 255); v >>= 8; }
    return s;
  };
  std::string body, index;
  for (const auto &[name, data] : files) {
    auto header = le(20) + le(0,8) + le(crc32(data),4) + le(data.size(),4) + le(data.size(),4) +
                  le(name.size()) + le(0);
    index += "PK\x01\x02" + le(20) + header + le(0,10) + le(body.size(),4) + name;
    body += "PK\x03\x04" + header + name + data;
  }
  return body + index + "PK\x05\x06" + le(0,4) + le(files.size()) + le(files.size()) +
         le(index.size(),4) + le(body.size(),4) + le(0);
}
const std::string archive0843 = "https://acg-download.struffelproductions.com/file/ambientCG-Web/download/Wood099_5jRbQ1OF/Wood099_1K-PNG.zip";
}  // namespace

void tests_online_materials() {
  test("0983: Poly Haven and Openverse cards show separate previews and inspect the clicked item", [] {
    Editor ed;
    ed.init_headless(960,640);
    ed.record_buttons_for_test(true);
    auto &u = ed.ui_mut_for_test();
    Image image;
    image.resize(960,640);
    const int cell = u.px(180);
    Recti grid{10,20,2*cell+u.px(14),600};
    double now = 0;
    for (auto provider : {online::Provider::Haven, online::Provider::Commons}) {
      online::Result page;
      for (int i = 0; i < 2; ++i) {
        online::Tile t;
        t.provider = provider;
        t.id = std::to_string(i+1);
        t.title = "Same name";
        t.source = "https://example.invalid/" + t.id;
        t.original = "candidate";
        t.pixels.assign(128*128,0xff123456u+i);
        page.tiles.push_back(t);
      }
      auto draw = [&](Recti hit = {}, bool press = false, bool busy = false) {
        u.in = {};
        u.in.mx = hit.x + hit.w/2;
        u.in.my = hit.y + hit.h/2;
        u.in.pressed[0] = u.in.down[0] = press;
        u.in.released[0] = !hit.empty() && !press;
        u.begin_frame(&image,now += 0.02);
        auto action = online::draw_results(u,grid,page,busy);
        u.end_frame();
        return action;
      };
      draw();
      const int x = grid.x+cell/2, y = grid.y+u.px(32);
      CHECK(image.row(y)[x] == 0xff123456u);
      CHECK(image.row(y)[x+cell] == 0xff123457u);
      Recti source{}, inspect{};
      for (const auto &c : u.controls) if (c.r.x >= grid.x+cell) {
        if (c.label == "Source Page") source = c.r;
        if (c.label == "Inspect Files") inspect = c.r;
      }
      CHECK(!source.empty() && !inspect.empty());
      CHECK(source.y >= grid.y+u.px(128) && inspect.y >= source.bottom());
      draw(source,true);
      CHECK(draw(source).source == page.tiles[1].source);
      draw(inspect,true);
      CHECK(draw(inspect).inspect == 1);
      draw(inspect,true,true);
      CHECK(draw(inspect,false,true).inspect == -1);
      page.tiles[1].inspected = true;
      page.tiles[1].offers = {{1024,1048576,{}},{2048,2097152,{}}};
      page.tiles[1].choice = 1;
      draw();
      Recti download{};
      CHECK(ed.button_rect_for_test("Download 2.00 MiB",download));
      draw(download,true);
      CHECK(draw(download).download == 1);
      CHECK(page.tiles[1].choice == 1);
      page.tiles[0].pixels.clear();
      page.tiles[1].pixels.resize(1);
      draw();
      CHECK(image.row(y)[x] != 0xff123456u && image.row(y)[x+cell] != 0xff123457u);
      Recti full = grid;
      grid.h = u.px(40);
      page.tiles[0].pixels.assign(128*128,0xff765432u);
      image.row(grid.bottom())[x] = 0xffaabbccu;
      draw();
      CHECK(image.row(y)[x] == 0xff765432u && image.row(grid.bottom())[x] == 0xffaabbccu);
      grid = full;
    }
  });
  test("0983: canceled and failed refresh keep the old page and successful navigation resets scroll", [] {
    Editor ed;
    ed.init_headless(960,640);
    auto &u = ed.ui_mut_for_test();
    online::Catalog catalog;
    catalog.offset = 6;
    catalog.query = "wood";
    catalog.page.tiles.resize(1);
    catalog.page.tiles.front().id = "previous";
    const auto scroll = u.id("online_results");
    u.scroll_to(scroll,200);
    catalog.pending_query = "brick";
    auto empty = online::browse(online::Provider::Haven,"brick",0,[](const std::string &, size_t) -> online::Reply {
      return {200,R"({"wood":{"type":1}})"};
    });
    CHECK(empty.listed && empty.tiles.empty());
    catalog.replace(u,empty,true);
    catalog.replace(u,{"Search failed."},false);
    CHECK(catalog.offset == 6 && catalog.query == "wood" && u.scroll_offset(scroll) == 200);
    CHECK(catalog.page.tiles.size() == 1 && catalog.page.tiles.front().id == "previous");
    catalog.replace(u,empty,false);
    CHECK(catalog.offset == 0 && catalog.query == "brick" && catalog.page.tiles.empty());
    CHECK(u.scroll_offset(scroll) == 0);
  });

  test("0870: Commons grayscale and RGB transparency keys survive offline reopen", [] {
    using namespace online;
    const auto root = fs::join(test_dir(), "transparent0870");
    fs::make_dirs(fs::join(root, "Assets"));
    Tile tile;
    tile.provider = Provider::Commons;
    tile.id = "456";
    tile.original = "https://upload.wikimedia.org/wikipedia/commons/a/ab/Tile.png";
    auto be32 = [](uint32_t n) {
      return std::string{char(n >> 24), char(n >> 16), char(n >> 8), char(n)};
    };
    auto chunk = [&](const std::string &tag, const std::string &data) {
      return be32(uint32_t(data.size())) + tag + data + be32(crc32(tag + data));
    };
    std::string png;
    auto get = [&](const std::string &address, size_t) -> Reply {
      if (address == tile.original) return {200, png};
      return {200, R"({"query":{"pages":[{"pageid":456,"imageinfo":[{"mime":"image/png","url":")" + tile.original +
                   R"(","width":2,"height":1,"size":)" + std::to_string(png.size()) +
                   R"(,"extmetadata":{"LicenseShortName":{"value":"CC0"},"LicenseUrl":{"value":"https://creativecommons.org/publicdomain/zero/1.0/"}}}]}]}})"};
    };
    auto save = [&]() {
      const auto checked = inspect(tile, get);
      CHECK(checked.tiles.size() == 1 && checked.tiles[0].offers.size() == 1);
      if (checked.tiles.empty()) return std::string();
      return acquire(checked.tiles[0], 0, root, get).image;
    };
    for (bool rgb : {false, true}) {
      const auto header = "\x89PNG\r\n\x1a\n" + chunk("IHDR", be32(2) + be32(1) + std::string{8, char(rgb ? 2 : 0), 0, 0, 0});
      const auto key = chunk("tRNS", rgb ? std::string{0, 1, 0, 2, 0, 3} : std::string{0, 1});
      // Deflated unfiltered row: [1,2] grayscale or [1,2,3] and [4,5,6] RGB.
      const auto pixels = chunk("IDAT", rgb ? std::string("\x78\x9c\x63\x60\x64\x62\x66\x61\x65\x03\x00\x00\x3f\x00\x16", 15)
                                            : std::string("\x78\x9c\x63\x60\x64\x02\x00\x00\x07\x00\x04", 11));
      const auto end = chunk("IEND", "");
      png = header + key + pixels + end;
      const auto image = save();
      Bitmap raster;
      std::string bytes, error;
      CHECK(!image.empty() && fs::read_file(fs::join(root, image), bytes) && decode_image_own(bytes, raster, error));
      CHECK(raster.rgba8.size() == 8 && raster.rgba8[3] == 0 && raster.rgba8[7] == 255);
      png = header + key + key + pixels + end;
      CHECK(save().empty());
      png = header + pixels + key + end;
      CHECK(save().empty());
      png = header + chunk("tRNS", "x") + pixels + end;
      CHECK(save().empty());
    }
  });

  test("0870: native package choices reject mismatches and cancellation and reopen offline without replacing a file", [] {
    using namespace online;
    CHECK(!fits_memory(8192,1,1024ull*1024*1024));
    CHECK(!fits_memory(4096,100,64ull*1024*1024));
    CHECK(fits_memory(8192,120*1024*1024,16ull*1024*1024*1024));
    CHECK(!fits_memory(16384,1,UINT64_MAX) && !fits_memory(1024,0,UINT64_MAX));
    const auto root = fs::join(test_dir(),"native0870");
    const auto assets = fs::join(root,"Assets");
    fs::make_dirs(assets);
    const auto png = solid(2048,256);
    std::string zip = package0843({{"Wood099_2K-PNG_Color.png",png},{"Wood099_2K-PNG_NormalGL.png",png}});
    const auto original = zip;
    const std::string file = "Wood099_2K-PNG.zip";
    const auto archive = archive0843.substr(0,archive0843.rfind('/')+1)+file;
    std::atomic<bool> stop{false};
    bool cancel = false;
    auto get = [&](const std::string &url,size_t) -> Reply {
      if (url.find("https://ambientcg.com/api/")==0)
        return {200,R"({"assets":[{"id":"Wood099","downloads":[{"size":)"+std::to_string(zip.size())+
              R"(,"url":"https://ambientcg.com/get?file=Wood099_2K-PNG.zip"},{"size":42,"url":"https://ambientcg.com/get?file=Wood099_1K-PNG.zip"},{"size":123,"url":"https://elsewhere.example/Wood099_4K-PNG.zip"},{"size":999999999,"url":"https://ambientcg.com/get?file=Wood099_8K-PNG.zip"}]}]})"};
      if (url == archive) { if (cancel) stop = true; return {200,zip}; }
      CHECK(url=="https://ambientcg.com/get?file="+file);
      return {302,{},archive};
    };
    auto r = search("wood",0,get);
    CHECK(r.tiles.size()==1 && r.tiles[0].offers.size()==2);
    if (r.tiles.empty() || r.tiles[0].offers.size()!=2) return;
    const auto &tile = r.tiles[0];
    CHECK(tile.offers[0].side==1024 && tile.offers[1].side==2048 && tile.offers[1].bytes==zip.size());
    const auto before = fs::list(assets).size();
    cancel = true;
    CHECK(acquire(tile,1,root,get,&stop).material.empty() && stop.load());
    cancel = false;
    stop = false;
    zip.pop_back();
    CHECK(acquire(tile,1,root,get).material.empty());
    zip = original;
    zip[0] ^= 1;
    CHECK(acquire(tile,1,root,get).material.empty());
    zip = package0843({{"Wood099_2K-PNG_Color.png",png},{"Wood099_2K-PNG_NormalGL.png",solid(2048,128)}});
    auto revised = tile;
    revised.offers[1].bytes = zip.size();
    CHECK(acquire(revised,1,root,get).material.empty());
    CHECK(fs::list(assets).size()==before);
    zip = original;
    auto saved = acquire(tile,1,root,get);
    CHECK(!saved.material.empty());
    if (saved.material.empty()) return;
    std::string persisted, after, credit;
    auto path = fs::join(root,saved.material);
    CHECK(fs::read_file(path,persisted));
    auto again = acquire(tile,1,root,get);
    CHECK(!again.material.empty() && again.material!=saved.material);
    Material reopened;
    CHECK(fs::read_file(path,after) && after==persisted && load_material_text(after,reopened));
    CHECK(!reopened.base_map.non_color && reopened.normal_map.non_color);
    CHECK(fs::read_file(fs::join(fs::parent(path),"Source.txt"),credit));
    CHECK(credit.find("native 2048x256")!=credit.npos && credit.find(file)!=credit.npos);
    Bitmap raster;
    std::string bytes,error;
    CHECK(fs::read_file(fs::join(root,reopened.base_map.path),bytes) && decode_image_own(bytes,raster,error));
    CHECK(raster.rgba8.size()==2048*256*4);
  });
  test("0869: Source Page shows the catalog destination and selects it only on release, offline", [] {
    auto page = online::browse(online::Provider::Haven, "stone", 0, [](const std::string &, size_t) -> online::Reply {
      return {200, R"({"stone_1":{"type":1}})"};
    });
    CHECK(page.tiles.size() == 1);
    if (page.tiles.size() != 1) return;
    Editor ed;
    ed.init_headless(960, 640);
    ed.record_buttons_for_test(true);
    auto &u = ed.ui_mut_for_test();
    Image image;
    image.resize(320, 120);
    Recti row{};
    double now = 0;
    auto draw = [&](bool press, bool release) {
      u.in = {};
      u.in.mx = row.x + row.w / 2;
      u.in.my = row.y + row.h / 2;
      u.in.pressed[0] = u.in.down[0] = press;
      u.in.released[0] = release;
      u.begin_frame(&image, now += 0.01);
      auto destination = online::source_page_button(u, page.tiles.front(), 10, 10, 200);
      u.end_frame();
      return destination;  // stop before the operating system opens a browser
    };
    CHECK(draw(false, false).empty());
    CHECK(ed.button_rect_for_test("Source Page", row) && !row.empty());
    if (row.empty()) return;
    const std::string expected = "https://polyhaven.com/a/stone_1";
    CHECK(u.tooltip_texts.size() == 1 && u.tooltip_texts.begin()->second == expected);
    CHECK(draw(true, false).empty());
    CHECK(draw(false, true) == expected);
    CHECK(draw(false, false).empty());
  });
  test("0984: Haven filters before fetching, binds previews to versions and tolerates missing images", [] {
    using namespace online;
    const std::string base = "https://cdn.polyhaven.com/asset_img/thumbs/stone984.png?width=256&height=256&format=";
    std::string version = "381b1765";
    int downloads = 0;
    auto get = [&](const std::string &url, size_t limit) -> Reply {
      if (url == "https://api.polyhaven.com/assets?type=textures") {
        std::string rows = R"({"stone984":{"type":1,"name":"Stone tile","categories":["Brick"],"img_version":")" +
          version + R"(","thumbnail_url":")" + base + "webp&v=" + version + R"("})";
        for (int i = 1; i <= 6; ++i)
          rows += ",\"misc"+std::to_string(i)+R"(":{"type":1,"tags":["brick"],"img_version":"381b1765","thumbnail_url":"https://example.org/trap.png"})";
        return {200,rows+"}"};
      }
      ++downloads;
      CHECK(url == base+"png&v="+version && limit == 1024*1024);
      if (downloads > 1) return {404,""};
      return {200,solid(255,256)};
    };
    auto page = browse(Provider::Haven,"BRICK",0,get);
    CHECK(page.more && page.tiles.size()==6 && downloads==1);
    if (page.tiles.size()!=6) return;
    const auto &tile = page.tiles[0];
    CHECK(tile.title=="Stone tile" && !tile.inspected && tile.offers.empty());
    CHECK(tile.pixels.size()==128*128 && tile.pixels[64*128+64]==0xff442211u);
    CHECK(page.tiles[1].pixels.empty());
    auto last = browse(Provider::Haven,"brick",6,get);
    CHECK(!last.more && last.tiles.size()==1 && downloads==1);
    auto cached = browse(Provider::Haven,"tile",0,get);
    CHECK(cached.tiles.size()==1 && cached.tiles[0].pixels==tile.pixels && downloads==1);
    version = "abcd1234";
    auto changed = browse(Provider::Haven,"tile",0,get);
    CHECK(changed.tiles.size()==1 && changed.tiles[0].pixels.empty() && downloads==2);
  });

  test("0984: bounded previews reject redirects and bad images, retry and matte transparent pixels", [] {
    using namespace online;
    Tile t;
    t.provider = Provider::Commons;
    t.id = "984";
    const std::string url = "https://upload.wikimedia.org/wikipedia/commons/thumb/a/ab/X984.png/250px-X984.png";
    Reply reply{200,solid(4),"https://example.org"};
    int calls = 0;
    auto get = [&](const std::string &, size_t) { ++calls; return reply; };
    CHECK(!load_preview(t,"https://example.org/X984.png",get) && calls==0);
    CHECK(!load_preview(t,url,get));
    reply = {200,solid(1025,1)};
    CHECK(!load_preview(t,url,get));
    reply = {200,solid(2)};
    reply.body[32] ^= 1;
    CHECK(!load_preview(t,url,get));
    reply = {200,std::string(1024*1024+1,'x')};
    CHECK(!load_preview(t,url,get));
    uint32_t pixels[] = {0x00ffffffu,0xff995511u};
    reply = {200,encode_png(pixels,2,1,2,true)};
    CHECK(load_preview(t,url,get) && calls==5);
    CHECK(t.pixels.size()==128*128 && t.pixels[127]==0xff30343au &&
          t.pixels[64*128]==0xff30343au && t.pixels[64*128+127]==0xff995511u);
    reply = {200,encode_jpeg(pixels,1,2,1)};
    Bitmap b;
    std::string error;
    const auto *bytes = reinterpret_cast<const uint8_t *>(reply.body.data());
    bool available = decode_jpeg_lib(bytes,reply.body.size(),b,error);
    CHECK(!decode_jpeg_lib(bytes,reply.body.size(),b,error,1));
    CHECK(load_preview(t,url+".jpg",get)==available);
    CHECK(t.pixels.size()==(available ? 128*128 : 0));
  });

  test("0869: Poly Haven restricts file hosts, binds GL data and saves offline credit", [] {
    using namespace online;
    auto root = fs::join(test_dir(),"haven0869");
    fs::make_dirs(fs::join(root,"Assets"));
    auto png = solid(1024,512);
    std::string host = "https://dl.polyhaven.org";
    int files = 0;
    auto get = [&](const std::string &url,size_t) -> Reply {
      if (url == "https://api.polyhaven.com/assets?type=textures")
        return {200,R"({"stone_1":{"type":1,"tags":["Slab"]},"../bad":{"type":1}})"};
      if (url == "https://api.polyhaven.com/files/stone_1") {
        std::string manifest;
        for (auto m : {"Diffuse","Rough","nor_gl"}) {
          std::string key = m;
          std::string role = key=="Diffuse" ? "diff" : to_lower(key);
          if (!manifest.empty()) manifest += ",";
          manifest += "\""+key+"\":{\"1k\":{\"png\":{\"size\":"+std::to_string(png.size())+
                      ",\"url\":\""+host+"/file/ph-assets/Textures/png/1k/stone_1/stone_1_"+role+"_1k.png\"}}}";
        }
        return {200,"{"+manifest+"}"};
      }
      ++files;
      return {200,png};
    };
    auto page = browse(Provider::Haven,"slab",0,get);
    CHECK(page.tiles.size()==1 && files==0);
    if (page.tiles.empty()) return;
    auto checked = inspect(page.tiles.front(),get);
    CHECK(checked.tiles.size()==1 && checked.tiles.front().bytes==png.size()*3);
    if (checked.tiles.empty()) return;
    auto &t = checked.tiles.front();
    std::atomic<bool> stop{true};
    CHECK(acquire(t,0,root,get,&stop).material.empty() && files==0);
    auto saved = acquire(t,0,root,get);
    CHECK(!saved.material.empty() && files==3);
    if (saved.material.empty()) return;
    std::string data;
    auto path = fs::join(root,saved.material);
    Material material;
    CHECK(fs::read_file(path,data) && load_material_text(data,material));
    CHECK(!material.base_map.non_color && material.normal_map.non_color && material.roughness_map.non_color);
    CHECK(fs::read_file(fs::join(fs::parent(path),"Source.txt"),data) && data.find("Poly Haven")!=data.npos &&
          data.find("1024x512")!=data.npos && data.find(net::sha256(png))!=data.npos);
    host = "https://invalid.example";
    CHECK(acquire(t,0,root,get).material.empty() && files==3);
    CHECK(browse(Provider::Haven,"",0,[](const std::string &,size_t) -> Reply { return {429}; }).tiles.empty());
  });
  test("0869: Openverse requires a matching Commons original and license before saving a standalone image", [] {
    using namespace online;
    auto root = fs::join(test_dir(),"commons0869");
    fs::make_dirs(fs::join(root,"Assets"));
    auto png = solid(256,128);
    const std::string original = "https://upload.wikimedia.org/wikipedia/commons/a/ab/Tile.png";
    std::string license = "CC-BY", url = original;
    int previews = 0;
    int files = 0;
    auto get = [&](const std::string &address,size_t) -> Reply {
      if (address.find("https://api.openverse.org/")==0)
        return {200,R"({"results":[{"source":"wikimedia","foreign_landing_url":"https://commons.wikimedia.org/w/index.php?curid=123","url":"https://upload.wikimedia.org/wikipedia/commons/a/ab/Tile.png","license":"cc0","license_version":"1.0","license_url":"https://creativecommons.org/publicdomain/zero/1.0/"}]})"};
      if (address=="https://upload.wikimedia.org/wikipedia/commons/thumb/a/ab/Tile.png/250px-Tile.png") {
        ++previews;
        return {200,solid(250,125)};
      }
      if (address.find("https://commons.wikimedia.org/w/api.php?")==0)
        return {200,R"({"query":{"pages":[{"pageid":123,"imageinfo":[{"mime":"image/png","url":")"+url+
                    R"(","width":256,"height":128,"size":)"+std::to_string(png.size())+
                    R"(,"extmetadata":{"LicenseShortName":{"value":")"+license+
                    R"("},"LicenseUrl":{"value":"https://creativecommons.org/publicdomain/zero/1.0/"}}}]}]}})"};
      CHECK(address==original);
      ++files;
      return {200,png};
    };
    auto page = browse(Provider::Commons,"tile",0,get);
    CHECK(page.tiles.size()==1);
    if (page.tiles.empty()) return;
    auto t = page.tiles.front();
    CHECK(previews == 1 && t.pixels.size() == 128 * 128);
    auto link = inspect(t,get);
    CHECK(link.tiles.size()==1 && link.tiles[0].offers.empty() && files==0);
    license = "CC0";
    auto verified = inspect(t,get);
    CHECK(verified.tiles.size()==1 && verified.tiles[0].offers.size()==1);
    if (verified.tiles.empty()) return;
    url += ".jpg";
    CHECK(acquire(verified.tiles[0],0,root,get).image.empty() && files==0);
    url = original;
    auto result = acquire(verified.tiles[0],0,root,get);
    CHECK(!result.image.empty() && result.material.empty() && files==1);
    CHECK(fs::exists(fs::join(root,result.image)));
    CHECK(!fs::exists(fs::join(root,"Assets/Commons_123/Commons_123.mat")));
  });
  test("0985: missing Commons preview keeps a source link and never downloads an original", [] {
    using namespace online;
    int requests = 0;
    auto get = [&](const std::string &address, size_t) -> Reply {
      ++requests;
      if (address.find("https://api.openverse.org/")==0)
        return {200,R"({"results":[{"source":"wikimedia","foreign_landing_url":"https://commons.wikimedia.org/w/index.php?curid=789","url":"https://upload.wikimedia.org/wikipedia/commons/b/b3/Sky.png","license":"cc0","license_version":"1.0","license_url":"https://creativecommons.org/publicdomain/zero/1.0/deed.en/"},{"source":"wikimedia","foreign_landing_url":"https://commons.wikimedia.org/w/index.php?curid=987","url":"https://upload.wikimedia.org/wikipedia/commons/b/b3/Unavailable.png","license":"by","license_version":"4.0"}]})"};
      CHECK(address == "https://upload.wikimedia.org/wikipedia/commons/thumb/b/b3/Sky.png/250px-Sky.png");
      return {404};
    };
    auto page = browse(Provider::Commons, "sky", 0, get);
    CHECK(requests == 2 && page.tiles.size() == 2);
    if (page.tiles.size() != 2) return;
    CHECK(page.tiles[0].pixels.empty() && !page.tiles[0].source.empty() && !page.tiles[0].original.empty());
    CHECK(page.tiles[1].pixels.empty() && page.tiles[1].original.empty());
    auto invalid = browse(Provider::Commons, "sky", 0, [](const std::string &, size_t) -> Reply {
      return {200, R"({"results":{}})"};
    });
    CHECK(invalid.message == "Unexpected catalog response.");
  });
  test("0856: offline errors leave local Slot 0 assignment usable and a downloaded material waits for assignment", [] {
    Editor ed;
    ed.init_headless(1280, 800);
    ed.record_buttons_for_test(true);
    ed.command("layout L(11:0)");
    ed.command("select Cube");
    auto *cube = ed.selected_object();
    CHECK(cube && cube->mesh_renderer());
    if (!cube || !cube->mesh_renderer()) return;
    const auto id = cube->id;
    auto trim = make_material("Trim", Vec3(0.5f));
    cube->mesh_renderer()->materials = {nullptr, trim};
    ed.mark_changed_for_test("Set up material slots");
    r34_steps(ed, 2);
    const auto project = fs::parent(ed.assets_dir_for_test());
    auto offline = [](const std::string &, size_t) { return online::Reply{}; };
    const auto search = online::search("stone", 0, offline);
    const auto failed = online::download("Wood099", project, offline);
    CHECK(search.tiles.empty() && search.message.find("internet") != std::string::npos);
    CHECK(failed.material.empty() && failed.message.find("internet") != std::string::npos);
    auto click = [&](const char *key) {
      Recti r;
      if (!ed.button_rect_for_test(key, r) || r.empty()) return false;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
      return true;
    };
    CHECK(click("New Material Asset"));
    const auto local = ed.material_selected_for_test();
    auto &slots = cube->mesh_renderer()->materials;
    CHECK(local && !slots.front());
    bool shows_slot = false;
    for (const auto &tip : ed.ui_for_test().tooltip_texts) shows_slot |= tip.second.find("Slot 0") != std::string::npos;
    CHECK(shows_slot && click("Assign to Selection"));
    CHECK(slots.size() == 2 && slots[0] == local && slots[1] == trim);
    const auto zip = package0843({{"Wood099_1K-PNG_Color.png", solid(1024)}});
    const auto saved = online::download("Wood099", project, [&](const std::string &url, size_t) -> online::Reply {
      if (url == archive0843) return {200, zip};
      return {302, {}, archive0843};
    });
    CHECK(!saved.material.empty() && slots.front() == local);
    if (saved.material.empty() || !local) return;
    ed.command("assignmat " + saved.material);
    ed.step_frame_headless();
    CHECK(slots.size() == 2 && slots.front() && slots.front()->asset_path == saved.material && slots.back() == trim);
    ed.command("undo");
    const auto &back = ed.scene().find(id)->mesh_renderer()->materials;
    CHECK(back.size() == 2 && back.front() && back.front()->asset_path == local->asset_path && back.back() && back.back()->name == "Trim");
    CHECK(fs::exists(fs::join(project, saved.material)));
  });

  test("Online materials (0843): opening and leaving the catalog works offline", [] {
    Editor ed;
    ed.init_headless(1600, 1200);
    ed.record_buttons_for_test(true);
    ed.command("window Materials");
    r34_steps(ed, 3);
    auto click = [&](const std::string &key) {
      Recti b;
      if (!ed.button_rect_for_test(key, b)) return false;
      r34_click(ed, b.x+b.w/2, b.y+b.h/2);
      r34_steps(ed, 2);
      return true;
    };
    Recti bounds;
    CHECK(click("Online"));
    CHECK(ed.button_rect_for_test("Search", bounds));
    CHECK(ed.button_rect_for_test("Materials", bounds) && bounds.w > 0);
    CHECK(click("Materials"));
    CHECK(ed.button_rect_for_test("Online", bounds));
  });
  // Explicit manual smoke only. Normal local runs and CI must never contact a provider.
  const char *live = std::getenv("BLENDITY_TEST_AMBIENTCG");
  if (live && std::string(live) == "download") test("AmbientCG live download (0843)", [] {
    Editor ed;
    ed.init_headless(1440, 960);
    ed.record_buttons_for_test(true);
    ed.command("layout L(11:0)");
    r34_steps(ed,3);
    auto click = [&](const char *prefix) {
      Recti target{};
      for (const auto &c : ed.ui_for_test().controls) {
        if (c.label.find(prefix) != 0) continue;
        target = c.r.intersect(c.clip);
        if (target.w > 0 && target.h > 0) break;
      }
      if (target.w <= 0 || target.h <= 0) return false;
      r34_click(ed,target.x+target.w/2,target.y+target.h/2);
      r34_steps(ed,2);
      return true;
    };
    CHECK(click("Online"));
    CHECK(click("Search"));
    using Clock = std::chrono::steady_clock;
    auto wait = [&](auto ready) {
      const auto end = Clock::now()+std::chrono::seconds(90);
      do {
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        ed.step_frame_headless();
        if (ready()) return true;
        Recti r;
        if (!ed.button_rect_for_test("Cancel",r)) break;
      } while (Clock::now()<end);
      return false;
    };
    const bool requested = wait([&] { return click("Download "); });
    CHECK(requested);
    if (!requested) return;
    CHECK(wait([&] { return ed.material_selected_for_test() != nullptr; }));
    auto mat = ed.material_selected_for_test();
    CHECK(mat && !mat->base_map.path.empty() && mat->name.find("ambientCG_") == 0);
    if (mat) std::printf("Selected %s with %s\n", mat->name.c_str(),mat->base_map.path.c_str());
  });
  test("Online materials (0843): escaped search, CC0 preview and a foreign thumbnail refused", [] {
    int calls = 0;
    auto result = online::search("clay & sand", 6, [&](const std::string &url, size_t) -> online::Reply {
      if (++calls == 1) {
        CHECK(url.find("q=clay%20%26%20sand&limit=6&offset=6") != std::string::npos);
        return {200, R"({"totalResults":22,"assets":[
          {"id":"Wood099","downloads":[{"size":1024,"url":"https://ambientcg.com/get?file=Wood099_1K-PNG.zip"}],
           "thumbnails":{"128-PNG":"https://acg-media.struffelproductions.com/file/ambientCG-Web/media/thumbnail/128-PNG/Wood099.png"}},
          {"id":"Wood098","thumbnails":{"128-PNG":"https://example.org/Wood098.png"}},{"id":"../bad"}]})"};
      }
      CHECK(url == "https://acg-media.struffelproductions.com/file/ambientCG-Web/media/thumbnail/128-PNG/Wood099.png");
      return {200, solid(128)};
    });
    CHECK(calls == 2 && result.more && result.tiles.size() == 2);
    if (result.tiles.size() != 2) return;
    CHECK(result.tiles[0].bytes == 1024 && result.tiles[0].pixels.size() == 128*128);
    CHECK(!result.tiles[0].pixels.empty() && result.tiles[0].pixels.front() == 0xff442211u);
    CHECK(result.tiles[1].pixels.empty() && !result.tiles[1].bytes);
  });
  test("Online materials (0843): maps and credit persist in a fresh project folder without overwrites", [] {
    std::string root = fs::join(test_dir(), "catalog0843");
    fs::make_dirs(fs::join(root, "Assets/ambientCG_Wood099"));
    auto old = fs::join(root,"Assets/ambientCG_Wood099/Color.png");
    CHECK(fs::write_file(old,"keep"));
    auto png = solid(1024,512);
    auto zip = package0843({{"Wood099_1K-PNG_Color.png",png},{"Wood099_1K-PNG_NormalGL.png",png},
                            {"Wood099_1K-PNG_Roughness.png",png},{"Wood099_1K-PNG_Metalness.png",png},
                            {"../escape.txt","bad"},{"other.blend","unused"}});
    auto get = [&](const std::string &address, size_t) -> online::Reply {
      if (address == archive0843) return {200,zip};
      CHECK(address == "https://ambientcg.com/get?file=Wood099_1K-PNG.zip");
      return {302,{},archive0843};
    };
    auto result = online::download("Wood099",root,get);
    CHECK(!result.material.empty());
    if (result.material.empty()) return;
    std::string text;
    CHECK(fs::read_file(old,text) && text == "keep");
    CHECK(fs::read_file(fs::join(root,result.material),text));
    Material mat;
    CHECK(load_material_text(text,mat));
    CHECK(!mat.base_map.non_color && !mat.base_map.path.empty() && mat.normal_map.non_color);
    CHECK(mat.roughness_map.non_color && mat.roughness == 1 && mat.metallic_map.non_color && mat.metallic == 1);
    auto folder = fs::parent(fs::join(root,result.material));
    CHECK(fs::exists(fs::join(root,mat.normal_map.path)));
    CHECK(fs::read_file(fs::join(folder,"Source.txt"),text) && text.find(net::sha256(zip)) != std::string::npos);
    CHECK(!fs::exists(fs::join(folder,"other.blend")) && !fs::exists(fs::join(root,"Assets/escape.txt")));
    zip = package0843({{"Wood099_1K-PNG_Color.png",solid(128)}});
    CHECK(online::download("Wood099",root,get).material.empty());
    zip.resize(8);
    CHECK(online::download("Wood099",root,get).material.empty());
    int calls = 0;
    auto bad = [&](const std::string &, size_t) -> online::Reply {
      ++calls;
      return {302,{},archive0843 + "/../../bad"};
    };
    CHECK(online::download("Wood099",root,bad).material.empty() && calls == 1);
    CHECK(online::download("../Wood099",root,bad).material.empty() && calls == 1);
  });
}
