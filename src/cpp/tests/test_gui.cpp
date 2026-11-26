// Unit tests: portable GUI core (navigation, library, scans, logs).

#include <cstdio>
#include <utility>

#include "sb/gui.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::gui::Tab;
  // Tabs: 8 in web-mock order, names match the shell.
  {
    std::size_t n = 0;
    const auto* tabs = sb::gui::all_tabs(&n);
    CHECK(n == 8 && tabs[0] == Tab::Home && tabs[1] == Tab::Library);
    CHECK(std::string(sb::gui::tab_name(Tab::Shaders)) == "Shaders");
    CHECK(std::string(sb::gui::tab_name(Tab::Docs)) == "Docs");
  }
  sb::gui::AppModel app;
  CHECK(app.active_tab() == Tab::Home);
  app.select_tab(Tab::Logs);
  CHECK(app.active_tab() == Tab::Logs);
  CHECK(app.session_status() == "not started");
  app.set_session_status("scanning");
  CHECK(app.session_status() == "scanning");
  // Library: add/dedupe/select/remove.
  {
    sb::gui::TitleEntry e;
    e.name = "game";
    e.root = "D:/game";
    e.exe = "game.exe";
    CHECK(app.add_title(e));
    CHECK(!app.add_title(e));  // same root: rejected
    CHECK(app.titles().size() == 1);
    CHECK(app.select_title("D:/game"));
    CHECK(!app.select_title("D:/missing"));
    CHECK(app.selected_title().value_or("") == "D:/game");
    CHECK(app.remove_title("D:/game"));
    CHECK(app.titles().empty() && !app.selected_title().has_value());
    CHECK(!app.remove_title("D:/game"));
  }
  // Scan lifecycle drives title status.
  {
    sb::gui::TitleEntry e;
    e.root = "R";
    app.add_title(e);
    CHECK(app.start_scan("R", 100));
    CHECK(app.titles().front().status == sb::gui::TitleStatus::Scanning);
    CHECK(app.update_scan("R", 40));
    CHECK(app.scan_for("R").value_or(sb::gui::ScanTask{}).processed == 40);
    CHECK(app.update_scan("R", 9999));  // clamps to total
    CHECK(app.scan_for("R").value().processed == 100);
    CHECK(app.finish_scan("R", true, ""));
    CHECK(app.titles().front().status == sb::gui::TitleStatus::Ready);
    CHECK(!app.update_scan("R", 1));  // done: no more updates
    CHECK(!app.start_scan("missing", 10));
    app.start_scan("R", 5);
    CHECK(app.finish_scan("R", false, "boom"));
    CHECK(app.titles().front().status == sb::gui::TitleStatus::Failed);
    CHECK(!app.finish_scan("R", true, ""));  // already done
  }
  // Logs: bounded feed + clear + diag export.
  {
    for (int i = 0; i < 600; ++i)
      app.append_log(sb::gui::Level::Info, "line " + std::to_string(i));
    CHECK(app.logs().size() == 512);
    CHECK(app.logs().front().text == "line 88");
    app.append_log(sb::gui::Level::Error, "bad");
    CHECK(app.logs().back().level == sb::gui::Level::Error);
    auto d = app.export_diag();
    CHECK(d.find("SeriesBridge diag") != std::string::npos);
    CHECK(d.find("bad") != std::string::npos);
    app.clear_logs();
    CHECK(app.logs().empty());
  }
  // Settings.
  {
    app.set_data_root("C:/sb");
    app.set_present("off");
    app.set_frame_cap_us(8333);
    CHECK(app.settings().data_root == "C:/sb");
    CHECK(app.settings().present == "off");
    CHECK(app.settings().frame_cap_us == 8333);
  }
  // Graphics panel: preset parse + validation + summary.
  {
    CHECK(sb::gui::parse_preset("quality").value() ==
          sb::gui::FsrPreset::Quality);
    CHECK(sb::gui::parse_preset("OFF").value() == sb::gui::FsrPreset::Off);
    CHECK(!sb::gui::parse_preset("nope").has_value());
    sb::gui::GraphicsConfig g;  // 1280x720 -> 1920x1080 Quality default
    CHECK(sb::gui::validate_graphics(g).empty());
    CHECK(sb::gui::graphics_summary(g).find("1280x720") !=
          std::string::npos);
    g.preset = sb::gui::FsrPreset::Performance;  // wants 2.0x, has 1.5x
    CHECK(!sb::gui::validate_graphics(g).empty());
    g.preset = sb::gui::FsrPreset::Off;
    CHECK(sb::gui::validate_graphics(g).empty());
    g.render_w = 0;
    CHECK(!sb::gui::validate_graphics(g).empty());
    g.render_w = 1280;
    g.output_w = 640;  // output smaller than render
    CHECK(!sb::gui::validate_graphics(g).empty());
    app.set_graphics(g);
    CHECK(app.graphics().output_w == 640);
  }
  // Memory panel: validation + summary + format.
  {
    sb::gui::MemoryView m;
    CHECK(sb::gui::validate_memory(m).empty());
    CHECK(sb::gui::format_bytes(0) == "0 B");
    CHECK(sb::gui::format_bytes(1ull << 30).find("GiB") !=
          std::string::npos);
    CHECK(sb::gui::memory_summary(m).find("4 window") != std::string::npos);
    m.windows = 8;
    CHECK(!sb::gui::validate_memory(m).empty());  // needs heap flag
    m.heap_windows = true;
    CHECK(sb::gui::validate_memory(m).empty());
    m.windows = 5;
    CHECK(!sb::gui::validate_memory(m).empty());
    m.windows = 4;
    m.heap_windows = false;
    m.budget_bytes = 100;
    m.usage_bytes = 200;
    CHECK(!sb::gui::validate_memory(m).empty());  // over budget
    m.budget_bytes = 0;
    m.usage_bytes = 0;
    m.committed_bytes = 1;
    m.total_bytes = 0;
    CHECK(!sb::gui::validate_memory(m).empty());
    app.set_memory(m);
  }
  // Shaders panel: job lifecycle + rows.
  {
    CHECK(app.start_shader_job("R", 2));
    sb::gui::ShaderRow r0{"s0", "VS", "ok", "key0", 3};
    sb::gui::ShaderRow r1{"s1", "PS", "ok", "key1", 4};
    CHECK(app.push_shader_row("R", r0));
    CHECK(app.push_shader_row("R", r1));
    auto j = app.shader_job_for("R");
    CHECK(j.has_value() && j->rows.size() == 2 && j->processed == 2);
    CHECK(app.finish_shader_job("R"));
    CHECK(!app.push_shader_row("R", r0));  // done: no more rows
    CHECK(app.start_shader_job("R2", 1));
    CHECK(app.cancel_shader_job("R2"));
    CHECK(app.shader_job_for("R2")->cancelled);
    CHECK(!app.cancel_shader_job("R2"));  // already done
  }
  // Compat panel: stub dedupe + lines + summary.
  {
    app.record_stub_hit("d3d12_x.dll", "D3D12CreateDevice", "Stub");
    app.record_stub_hit("d3d12_x.dll", "D3D12CreateDevice", "Stub");
    app.record_stub_hit("xg.dll", "XGameUiShow", "Stub");
    CHECK(app.stub_hits().size() == 2);
    CHECK(app.stub_hits()[0].hits == 2);
    app.set_frame_line("60 Hz (16667 us)");
    app.set_dstorage_line("queue file cap 128 pri -1..2");
    CHECK(app.frame_line().find("16667") != std::string::npos);
    CHECK(app.compat_summary().find("2 stub") != std::string::npos);
  }
  // Logs filter: level mask + case-insensitive query.
  {
    app.clear_logs();
    app.append_log(sb::gui::Level::Info, "scan started");
    app.append_log(sb::gui::Level::Warn, "budget Tight");
    app.append_log(sb::gui::Level::Error, "SCAN failed");
    sb::gui::LogFilter f;
    CHECK(app.filtered_logs(f).size() == 3);
    f.show_info = false;
    CHECK(app.filtered_logs(f).size() == 2);
    f.show_info = true;
    f.show_warn = false;
    f.show_error = false;
    CHECK(app.filtered_logs(f).size() == 1);
    f.show_warn = true;
    f.show_error = true;
    f.query = "scan";
    CHECK(app.filtered_logs(f).size() == 2);  // matches both cases
    f.query = "budget";
    CHECK(app.filtered_logs(f).size() == 1);
  }
  // Docs bundle: six pages, slug lookup.
  {
    CHECK(sb::gui::all_docs().size() == 6);
    auto b = sb::gui::doc_body("legal");
    CHECK(b.has_value() && b->find("lawfully") != std::string::npos);
    CHECK(!sb::gui::doc_body("missing").has_value());
  }
  // Title scan-result bookkeeping.
  {
    sb::gui::TitleEntry e;
    e.root = "T";
    CHECK(app.add_title(e));
    CHECK(app.set_title_scan_result("T", 12, 3456, "game.exe", ""));
    CHECK(app.titles().back().files == 12);
    CHECK(!app.set_title_scan_result("missing", 1, 1, "", ""));
    CHECK(app.set_title_identity("T", "game.exe", "My Game", "pub.game"));
    CHECK(app.titles().back().display_name == "My Game");
    CHECK(app.titles().back().identity == "pub.game");
    CHECK(!app.set_title_identity("missing", "", "", ""));
  }
  // Shader blobs: sb_dxbc/sb_rdna mirror over synthetic containers.
  {
    auto container = [](const std::string& fourcc,
                        const std::string& payload) {
      std::vector<std::uint8_t> b(40, 0);
      b[0] = 'D';
      b[1] = 'X';
      b[2] = 'B';
      b[3] = 'C';
      b[28] = 1;  // one part
      b[32] = 40;  // part header at 40
      b.insert(b.end(), {static_cast<std::uint8_t>(fourcc[0]),
                         static_cast<std::uint8_t>(fourcc[1]),
                         static_cast<std::uint8_t>(fourcc[2]),
                         static_cast<std::uint8_t>(fourcc[3])});
      const std::uint32_t n = static_cast<std::uint32_t>(payload.size());
      b.insert(b.end(),
               {static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(n >> 8),
                static_cast<std::uint8_t>(n >> 16),
                static_cast<std::uint8_t>(n >> 24)});
      b.insert(b.end(), payload.begin(), payload.end());
      return b;
    };
    auto xb = container("DXIL", "XDATNOBC");
    auto v = sb::gui::analyze_blob("a", xb.data(), xb.size(), "VS");
    CHECK(v.kind == "xbox-native" && v.stage == "VS");
    CHECK(v.status == "queued (xbox-native)" && v.bytes == xb.size());
    auto dx = container("DXIL", "........");
    CHECK(sb::gui::analyze_blob("b", dx.data(), dx.size(), "").kind ==
          "dxil");
    CHECK(sb::gui::analyze_blob("b", dx.data(), dx.size(), "").stage == "?");
    auto sh = container("SHEX", "........");
    CHECK(sb::gui::analyze_blob("c", sh.data(), sh.size(), "").kind ==
          "dxbc");
    auto rt = container("RTS0", "........");
    CHECK(sb::gui::analyze_blob("d", rt.data(), rt.size(), "").kind ==
          "dxbc");
    const std::uint8_t pgm[] = {0, 0, 0x81, 0xBF, 1, 2, 3, 4,
                                0, 0, 0x81, 0xBF};
    auto r = sb::gui::analyze_blob("e", pgm, sizeof(pgm), "CS");
    CHECK(r.kind == "rdna2-raw" && r.programs == 2);
    CHECK(sb::gui::count_rdna_programs(pgm, sizeof(pgm)) == 2);
    const std::uint8_t elf[] = {0x7F, 'E', 'L', 'F', 0, 0};
    CHECK(sb::gui::analyze_blob("f", elf, sizeof(elf), "").kind == "elf");
    const std::uint8_t junk[] = {1, 2, 3, 4, 5};
    auto u = sb::gui::analyze_blob("g", junk, sizeof(junk), "");
    CHECK(u.kind == "unknown" && u.status == "unknown-kind");
    auto em = sb::gui::analyze_blob("h", nullptr, 0, "");
    CHECK(em.kind == "empty" && em.status == "bad (empty)");
    auto row = sb::gui::row_from_blob(v);
    CHECK(row.id == "a" && row.stage == "VS" && row.key.empty());
    // FNV-1a64 exact vector: empty input hashes to the offset basis.
    CHECK(sb::gui::demo_key16("") == "cbf29ce484222325");
    CHECK(sb::gui::demo_key16("a").size() == 16);
    CHECK(sb::gui::demo_key16("a") != sb::gui::demo_key16("b"));
  }
  // Shader job: blob queue + demo-key prepare + retotal.
  {
    CHECK(!app.queue_blob_row("missing", "x", nullptr, 0, ""));
    CHECK(app.start_shader_job("B", 0));
    const std::uint8_t pgm[] = {0, 0, 0x81, 0xBF};
    CHECK(app.queue_blob_row("B", "p0", pgm, sizeof(pgm), "PS"));
    CHECK(app.queue_blob_row("B", "empty", nullptr, 0, ""));
    auto j = app.shader_job_for("B");
    CHECK(j.has_value() && j->rows.size() == 2);
    CHECK(j->rows[0].status == "queued (rdna2-raw)");
    CHECK(app.retotal_scan("R", 0) == false);  // R's scan finished long ago
    CHECK(app.start_scan("T", 0));
    CHECK(app.retotal_scan("T", 40));
    CHECK(app.scan_for("T")->total == 40);
    CHECK(app.update_scan("T", 999));  // clamps to the new total
    CHECK(app.scan_for("T")->processed == 40);
    CHECK(app.finish_scan("T", true, ""));
    CHECK(!app.retotal_scan("T", 50));  // done: no retotal
    auto prepped = app.prepare_shader_job("B");
    CHECK(prepped.has_value() && prepped.value() == 2);
    auto j2 = app.shader_job_for("B");
    CHECK(j2->done && j2->rows[0].key.size() == 16);
    CHECK(j2->rows[0].status == "cached (demo key)");
    CHECK(!app.prepare_shader_job("B").has_value());  // done: no prepare
    CHECK(!app.prepare_shader_job("missing").has_value());
  }
  // Shader job live-stream retotal (scan worker grows the total per find).
  {
    CHECK(!app.retotal_shader_job("missing", 3));
    CHECK(app.start_shader_job("S", 0));
    CHECK(app.retotal_shader_job("S", 1));
    CHECK(app.shader_job_for("S")->total == 1);
    sb::gui::ShaderRow r0{"live0", "VS", "queued (dxbc)", "", 0};
    CHECK(app.push_shader_row("S", r0));
    CHECK(app.shader_job_for("S")->processed == 1);
    CHECK(app.retotal_shader_job("S", 2));
    // prepare finishes the job: no further retotal.
    CHECK(app.prepare_shader_job("S").has_value());
    CHECK(!app.retotal_shader_job("S", 9));
    // Cancelled jobs refuse retotal too.
    CHECK(app.start_shader_job("S2", 0));
    CHECK(app.cancel_shader_job("S2"));
    CHECK(!app.retotal_shader_job("S2", 5));
  }
  // Chunked prepare + pause/resume + measured fraction.
  {
    CHECK(app.start_shader_job("P", 5));
    for (int i = 0; i < 5; ++i) {
      char id[16];
      std::snprintf(id, sizeof(id), "p%d", i);
      sb::gui::ShaderRow r{id, "PS", "queued", "", 0};
      CHECK(app.push_shader_row("P", r));
    }
    auto s1 = app.prepare_shader_job_step("P", 2);
    CHECK(s1.has_value() && s1->labeled == 2 && !s1->finished);
    auto s2 = app.prepare_shader_job_step("P", 2);
    CHECK(s2.has_value() && s2->labeled == 2 && !s2->finished);
    auto frac = sb::gui::shader_prepare_fraction(
        app.shader_job_for("P").value());
    CHECK(frac.has_value() && *frac > 0.79 && *frac < 0.81);  // 4/5
    auto s3 = app.prepare_shader_job_step("P", 99);
    CHECK(s3.has_value() && s3->labeled == 1 && s3->finished);
    CHECK(app.shader_job_for("P")->done);
    CHECK(!app.prepare_shader_job_step("P", 2).has_value());  // done
    CHECK(!app.prepare_shader_job_step("missing", 2).has_value());
  }
  {
    CHECK(app.start_shader_job("Q", 2));
    sb::gui::ShaderRow r0{"q0", "VS", "queued", "", 0};
    sb::gui::ShaderRow r1{"q1", "VS", "queued", "", 0};
    CHECK(app.push_shader_row("Q", r0));
    CHECK(app.push_shader_row("Q", r1));
    CHECK(!app.prepare_shader_job_step("Q", 0).has_value());  // no-op
    CHECK(app.pause_shader_job("Q"));
    CHECK(!app.pause_shader_job("Q"));  // already paused
    CHECK(!app.prepare_shader_job_step("Q", 2).has_value());  // gated
    CHECK(app.resume_shader_job("Q"));
    CHECK(!app.resume_shader_job("Q"));  // not paused
    auto s = app.prepare_shader_job_step("Q", 1);
    CHECK(s.has_value() && s->labeled == 1 && !s->finished);
    auto frac = sb::gui::shader_prepare_fraction(
        app.shader_job_for("Q").value());
    CHECK(frac.has_value() && *frac > 0.49 && *frac < 0.51);  // 1/2
    CHECK(!app.pause_shader_job("missing"));
    CHECK(!app.resume_shader_job("missing"));
    // Empty job: nothing to measure. Untotaled rows use rows as denom.
    CHECK(app.start_shader_job("E", 0));
    CHECK(!sb::gui::shader_prepare_fraction(
               app.shader_job_for("E").value())
               .has_value());
    CHECK(app.start_shader_job("U", 0));
    sb::gui::ShaderRow ru{"u0", "PS", "cached (demo key)", "k", 0};
    CHECK(app.push_shader_row("U", ru));
    auto fu = sb::gui::shader_prepare_fraction(
        app.shader_job_for("U").value());
    CHECK(fu.has_value() && *fu > 0.99);  // 1/1
    // Cancelled jobs refuse step + pause.
    CHECK(app.start_shader_job("X", 1));
    CHECK(app.cancel_shader_job("X"));
    CHECK(!app.prepare_shader_job_step("X", 1).has_value());
    CHECK(!app.pause_shader_job("X"));
    CHECK(!app.resume_shader_job("X"));
  }
  // Budget pressure + UMA layout mirrors.
  {
    sb::gui::BudgetSample unknown{0, 0, 0};
    CHECK(sb::gui::pressure_for(unknown) == "Tight");
    CHECK(sb::gui::pressure_for({1000, 1001, 0}) == "Over");
    CHECK(sb::gui::pressure_for({1000, 950, 0}) == "Tight");  // at the line
    CHECK(sb::gui::pressure_for({1000, 100, 0}) == "Ok");
    CHECK(sb::gui::pressure_for({1000, 100, 0}, 99.0) == "Ok");  // clamped h
    sb::gui::MemoryView base;
    base.windows = 8;
    base.heap_windows = true;
    auto m = sb::gui::memory_from_sample(base, {1000, 100, 0});
    CHECK(m.pressure == "Ok" && m.windows == 8 && m.budget_bytes == 1000);
    CHECK(sb::gui::validate_uma_layout(4, false, 1ull << 32, 64 * 1024)
              .empty());
    CHECK(!sb::gui::validate_uma_layout(5, false, 1ull << 32, 64 * 1024)
               .empty());
    CHECK(!sb::gui::validate_uma_layout(4, false, 1, 64 * 1024).empty());
    CHECK(!sb::gui::validate_uma_layout(4, false, 1ull << 32, 1).empty());
    CHECK(!sb::gui::validate_uma_layout(8, false, 1ull << 32, 64 * 1024)
               .empty());
    const std::uint64_t max4 = 4 * ((4096ull << 20) - 65536ull);
    CHECK(!sb::gui::validate_uma_layout(4, false, 0, max4 + 65536).empty());
  }
  // DLL-name extraction + stub-record import.
  {
    // (Built with concatenation: a "\x00abc" literal would merge into one
    // escape and eat the text.)
    const std::string head = std::string("\x00", 1) + "KERNEL32.DLL" +
                             std::string("\x00", 1) + "abc d3d12_xs.DLL!x";
    const std::string raw =
        head + " A.DLL a.dll " + std::string(70, 'x') + ".dll end";
    std::vector<std::uint8_t> b(raw.begin(), raw.end());
    auto names = sb::gui::extract_dll_names(b.data(), b.size());
    CHECK(names.size() == 3);  // kernel32, d3d12, A.DLL (70x-run discarded)
    CHECK(names[0] == "KERNEL32.DLL" && names[1] == "d3d12_xs.DLL");
    CHECK(sb::gui::extract_dll_names(nullptr, 0).empty());
    const std::size_t before = app.stub_hits().size();
    app.import_stub_records({{"kernel32.dll", "", "System", 2},
                             {"d3d12_xs.dll", "", "Unsupported", 1}});
    CHECK(app.stub_hits().size() == before + 2);
    app.record_stub_hit("kernel32.dll", "", "System", 3);
    CHECK(app.stub_hits().back().hits == 5);
  }
  // Shader discovery + frame lines + DXGI feed seam.
  {
    CHECK(sb::gui::is_shader_candidate_name("a/shader.cso", 100));
    CHECK(sb::gui::is_shader_candidate_name("A/CSO.DXIL", 100));
    CHECK(sb::gui::is_shader_candidate_name("x/file.SBCS", 16ull << 20));
    CHECK(!sb::gui::is_shader_candidate_name("x/game.exe", 100));
    CHECK(!sb::gui::is_shader_candidate_name("x/noext", 100));
    CHECK(!sb::gui::is_shader_candidate_name("", 100));
    CHECK(!sb::gui::is_shader_candidate_name("x/a.cso", (16ull << 20) + 1));
    CHECK(sb::gui::shader_id_from_relative("Shaders\\A.CSO") ==
          "shaders/a.cso");
    // effective_frame_interval_us mirrors sb_frame (min + 1000 floor).
    CHECK(sb::gui::effective_frame_interval_us(16667, false, 0).value() ==
          16667);
    CHECK(!sb::gui::effective_frame_interval_us(0, false, 0).has_value());
    CHECK(!sb::gui::effective_frame_interval_us(16667, true, 0).has_value());
    CHECK(sb::gui::effective_frame_interval_us(16667, true, 8333).value() ==
          8333);
    CHECK(sb::gui::effective_frame_interval_us(16667, true, 100).value() ==
          1000);
    CHECK(sb::gui::frame_interval_valid(16667, false));
    CHECK(!sb::gui::frame_interval_valid(8333, false));
    CHECK(sb::gui::frame_interval_valid(8333, true));
    CHECK(!sb::gui::frame_interval_valid(12345, false));
    CHECK(sb::gui::frame_line_for_cap(0).find("uncapped") !=
          std::string::npos);
    CHECK(sb::gui::frame_line_for_cap(16667).find("60 Hz") !=
          std::string::npos);
    CHECK(sb::gui::frame_line_for_cap(8333).find("120 Hz") !=
          std::string::npos);
    CHECK(sb::gui::frame_line_for_cap(8333).find("120 Hz display") !=
          std::string::npos);
    CHECK(sb::gui::frame_line_for_cap(12345).find("non-standard") !=
          std::string::npos);
    // AdapterFeed: UMA keeps local; discrete keeps the worse pool.
    {
      sb::gui::MemoryView base;
      sb::gui::AdapterFeed uma;
      uma.uma = true;
      uma.local = {1000, 100, 0};
      uma.non_local = {1000, 9999, 0};
      uma.has_non_local = true;
      CHECK(sb::gui::feed_sample_for(uma).usage_bytes == 100);
      CHECK(sb::gui::memory_from_feed(base, uma).pressure == "Ok");
      sb::gui::AdapterFeed disc;
      disc.uma = false;
      disc.local = {1000, 100, 0};      // Ok
      disc.non_local = {1000, 9999, 0};  // Over
      disc.has_non_local = true;
      auto worst = sb::gui::feed_sample_for(disc);
      CHECK(worst.usage_bytes == 9999);
      CHECK(sb::gui::memory_from_feed(base, disc).pressure == "Over");
      sb::gui::AdapterFeed tie;
      tie.uma = false;
      tie.local = {1000, 100, 0};
      tie.non_local = {2000, 200, 0};  // both Ok; non-local holds more
      tie.has_non_local = true;
      CHECK(sb::gui::feed_sample_for(tie).usage_bytes == 200);
      sb::gui::AdapterFeed nofeed;
      nofeed.uma = false;  // no second pool: local wins by default
      nofeed.local = {1000, 100, 0};
      nofeed.has_non_local = false;
      CHECK(sb::gui::feed_sample_for(nofeed).usage_bytes == 100);
    }
  }
  // DirectStorage queue line (sb_dstorage create-queue mirrors).
  {
    CHECK(sb::gui::dstorage_line_for(128, 0, false) ==
          "queue file cap 128 pri 0");
    CHECK(sb::gui::dstorage_line_for(64, 2, true) ==
          "queue memory cap 64 pri 2");
    CHECK(sb::gui::dstorage_line_for(1, 0, false).find("invalid") !=
          std::string::npos);
    CHECK(sb::gui::dstorage_line_for(128, 3, false).find("invalid") !=
          std::string::npos);
    CHECK(sb::gui::dstorage_line_for(128, 0, true).find("invalid") !=
          std::string::npos);
    CHECK(sb::gui::dstorage_line_for(70000, 0, false).find("invalid") !=
          std::string::npos);
    CHECK(sb::gui::dstorage_line_for(2, -1, false).find("invalid") ==
          std::string::npos);
  }
  // Round 17: kind/bytes rows, job summary, dstorage spec, compat issues, feed summary.
  {
    const std::uint8_t dxbc[] = {'D', 'X', 'B', 'C'};
    auto v = sb::gui::analyze_blob("k", dxbc, 0, "");
    CHECK(v.kind == "empty");
    const std::uint8_t pgm[] = {0, 0, 0x81, 0xBF};
    auto r0 = sb::gui::analyze_blob("p", pgm, sizeof(pgm), "CS");
    auto row0 = sb::gui::row_from_blob(r0);
    CHECK(row0.kind == "rdna2-raw" && row0.bytes == sizeof(pgm));
    CHECK(row0.stage == "CS");
    // Summary over a mixed job: counts, cached, bytes, sorted kinds.
    sb::gui::ShaderJob mj;
    mj.title_root = "M";
    sb::gui::ShaderRow a{"a", "VS", "queued (dxbc)", "", 0, "dxbc", 100};
    sb::gui::ShaderRow b{"b", "PS", "cached (demo key)", "0123456789abcdef", 0, "dxbc", 200};
    sb::gui::ShaderRow c{"c", "CS", "queued", "", 0, "", 0};
    mj.rows.push_back(a);
    mj.rows.push_back(b);
    mj.rows.push_back(c);
    auto sum = sb::gui::shader_job_summary(mj);
    CHECK(sum.find("3 row(s)") != std::string::npos);
    CHECK(sum.find("1 cached") != std::string::npos);
    CHECK(sum.find("dxbc x2") != std::string::npos);
    CHECK(sum.find("synthetic x1") != std::string::npos);
    sb::gui::ShaderJob empty;
    CHECK(sb::gui::shader_job_summary(empty) == "0 rows");
  }
  // Structured dstorage validation mirrors the line suffixes.
  {
    CHECK(sb::gui::validate_dstorage_spec(128, 0, false).empty());
    CHECK(sb::gui::validate_dstorage_spec(2, -1, false).empty());
    CHECK(!sb::gui::validate_dstorage_spec(1, 0, false).empty());
    CHECK(!sb::gui::validate_dstorage_spec(70000, 0, false).empty());
    CHECK(!sb::gui::validate_dstorage_spec(128, 3, false).empty());
    CHECK(!sb::gui::validate_dstorage_spec(128, 0, true).empty());
    CHECK(sb::gui::validate_dstorage_spec(64, 2, true).empty());
    CHECK(sb::gui::dstorage_line_valid("queue file cap 128 pri 0"));
    CHECK(!sb::gui::dstorage_line_valid(sb::gui::dstorage_line_for(1, 0, false)));
    CHECK(sb::gui::validate_compat_lines("60 Hz (16667 us)", "queue file cap 128 pri 0").empty());
    CHECK(sb::gui::validate_compat_lines("1.00 Hz (1000000 us) [non-standard interval]", "queue file cap 128 pri 0").size() == 1);
    CHECK(sb::gui::validate_compat_lines("120 Hz (8333 us) [needs >=120 Hz display]", "queue file cap 128 pri 0").size() == 1);
    CHECK(sb::gui::validate_compat_lines("60 Hz (16667 us)", sb::gui::dstorage_line_for(1, 0, false)).size() == 1);
    CHECK(sb::gui::validate_compat_lines("x [non-standard interval]", sb::gui::dstorage_line_for(1, 0, false)).size() == 2);
  }
  // Feed summary strings for the Memory tab.
  {
    sb::gui::AdapterFeed uma;
    uma.uma = true;
    uma.local = {1ull << 30, 100ull << 20, 0};
    auto su = sb::gui::feed_summary(uma);
    CHECK(su.find("UMA") != std::string::npos && su.find("local") != std::string::npos);
    sb::gui::AdapterFeed disc;
    disc.uma = false;
    disc.local = {1000, 100, 0};
    disc.non_local = {1000, 9999, 0};
    disc.has_non_local = true;
    auto sd = sb::gui::feed_summary(disc);
    CHECK(sd.find("discrete") != std::string::npos && sd.find("worst=Over") != std::string::npos);
    sb::gui::AdapterFeed unk;
    unk.uma = true;
    unk.local = {0, 0, 0};
    CHECK(sb::gui::feed_summary(unk).find("unknown") != std::string::npos);
  }
  // Round 22: display config (Resolution doc sections 9/14), reset, profiles.
  {
    CHECK(std::string(sb::gui::window_mode_name(
              sb::gui::WindowMode::Exclusive)) == "Exclusive");
    CHECK(sb::gui::parse_window_mode("borderless").value() ==
          sb::gui::WindowMode::Borderless);
    CHECK(sb::gui::parse_window_mode("FULLSCREEN").value() ==
          sb::gui::WindowMode::Exclusive);
    CHECK(!sb::gui::parse_window_mode("crt").has_value());
    CHECK(sb::gui::parse_aspect("stretch").value() ==
          sb::gui::AspectPolicy::Stretch);
    CHECK(!sb::gui::parse_aspect("fisheye").has_value());
    CHECK(sb::gui::parse_upscaler("spatial").value() ==
          sb::gui::Upscaler::Spatial);
    CHECK(!sb::gui::parse_upscaler("dlss").has_value());  // not promised
    sb::gui::DisplayConfig d = sb::gui::default_display();
    CHECK(sb::gui::validate_display(d).empty());
    d.monitor = "";
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    d.output_w = 20000;
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    d.refresh_num = 60;
    CHECK(!sb::gui::validate_display(d).empty());  // den 0: not auto
    d.refresh_den = 1;
    CHECK(sb::gui::validate_display(d).empty());
    d.refresh_num = 99999;
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    d.ui_scale = 5.0;
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    d.revert_seconds = 0;
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    d.dynamic_res = true;  // later milestone: honest issue
    CHECK(!sb::gui::validate_display(d).empty());
    d = sb::gui::default_display();
    CHECK(sb::gui::display_notes(d).empty());
    d.mode = sb::gui::WindowMode::Exclusive;
    CHECK(!sb::gui::display_notes(d).empty());
    d = sb::gui::default_display();
    d.aspect = sb::gui::AspectPolicy::Stretch;
    CHECK(!sb::gui::display_notes(d).empty());
    // Symbolic resolution: 0 output follows native, 0 window follows output.
    sb::gui::DisplayConfig r = sb::gui::default_display();
    CHECK(sb::gui::resolve_output(r, 1920, 1080) ==
          std::pair<std::uint32_t, std::uint32_t>(1920, 1080));
    r.output_w = 2560;
    r.output_h = 1440;
    CHECK(sb::gui::resolve_window(r, 2560, 1440) ==
          std::pair<std::uint32_t, std::uint32_t>(2560, 1440));
    r.window_w = 1280;
    r.window_h = 720;
    CHECK(sb::gui::resolve_window(r, 2560, 1440) ==
          std::pair<std::uint32_t, std::uint32_t>(1280, 720));
    // Effective requested-vs-effective line (doc section 14 layout).
    sb::gui::GraphicsConfig g0;
    auto line = sb::gui::effective_display_line(
        g0, sb::gui::default_display(), 1920, 1080);
    CHECK(line.find("render 1280x720 -> output 1920x1080") !=
          std::string::npos);
    CHECK(line.find("window Borderless 1920x1080") != std::string::npos);
    CHECK(line.find("auto refresh") != std::string::npos);
    sb::gui::DisplayConfig r2 = sb::gui::default_display();
    r2.output_w = 2560;
    r2.output_h = 1440;
    r2.refresh_num = 60000;
    r2.refresh_den = 1001;
    r2.vsync = false;
    auto line2 = sb::gui::effective_display_line(g0, r2, 1920, 1080);
    CHECK(line2.find("output 2560x1440") != std::string::npos);
    CHECK(line2.find("59.94 Hz") != std::string::npos);
    CHECK(line2.find("vsync off") != std::string::npos);
  }
  // Per-title profiles + reset-to-defaults (README/AGENTS rules).
  {
    sb::gui::AppModel m2;
    CHECK(!m2.profile_for("R").has_value());
    CHECK(m2.effective_graphics_for("R").render_w == 1280);  // global
    CHECK(!m2.set_title_profile("missing", sb::gui::GraphicsConfig{},
                                sb::gui::default_display()));
    sb::gui::GraphicsConfig pg;
    pg.render_w = 1600;
    pg.render_h = 900;
    pg.output_w = 1920;
    pg.output_h = 1080;
    pg.preset = sb::gui::FsrPreset::Balanced;
    sb::gui::DisplayConfig pd = sb::gui::default_display();
    pd.mode = sb::gui::WindowMode::Windowed;
    sb::gui::TitleEntry e;
    e.root = "R";
    CHECK(m2.add_title(e));
    CHECK(m2.set_title_profile("R", pg, pd));
    CHECK(m2.profile_for("R").has_value());
    CHECK(m2.effective_graphics_for("R").render_w == 1600);
    CHECK(m2.effective_display_for("R").mode ==
          sb::gui::WindowMode::Windowed);
    CHECK(m2.clear_title_profile("R"));
    CHECK(!m2.profile_for("R").has_value());
    CHECK(m2.effective_graphics_for("R").render_w == 1280);  // global again
    CHECK(m2.clear_title_profile("R"));  // no-op true
    // Reset keeps the library but restores panel defaults.
    CHECK(m2.set_title_profile("R", pg, pd));
    m2.set_frame_line("60 Hz (16667 us)");
    sb::gui::GraphicsConfig custom = m2.graphics();
    custom.render_w = 640;
    m2.set_graphics(custom);
    m2.reset_panels_to_defaults();
    CHECK(m2.graphics().render_w == 1280);
    CHECK(m2.display().mode == sb::gui::WindowMode::Borderless);
    CHECK(m2.settings().present == "on");
    CHECK(m2.frame_line() == "not run");
    CHECK(m2.titles().size() == 1);  // library kept, files untouched
    CHECK(m2.profile_for("R").has_value());  // profiles are per-title data
    auto diag = m2.export_diag();
    CHECK(diag.find("disp=") != std::string::npos);
    CHECK(diag.find("render 1280x720 -> output") != std::string::npos);
  }
  // Round 20: settings validation + library title labels.
  {
    sb::gui::Settings s;
    s.data_root = "";
    CHECK(!sb::gui::validate_settings(s).empty());
    s.data_root = "C:/sb";
    s.present = "maybe";
    CHECK(!sb::gui::validate_settings(s).empty());
    s.present = "on";
    CHECK(sb::gui::validate_settings(s).empty());
    s.present = "off";
    CHECK(sb::gui::validate_settings(s).empty());
    sb::gui::TitleEntry te;
    te.name = "game";
    te.root = "D:/game";
    CHECK(sb::gui::title_label(te).find("game  [D:/game]") != std::string::npos);
    te.exe = "game.exe";
    te.note = "capped";
    te.files = 12;
    te.bytes = 3456;
    auto lab = sb::gui::title_label(te);
    CHECK(lab.find("game.exe") != std::string::npos);
    CHECK(lab.find("capped") != std::string::npos);
    CHECK(lab.find("12 files") != std::string::npos);
    CHECK(lab.find("KiB") != std::string::npos || lab.find("B") != std::string::npos);
  }
  // Round 28: versioned config snapshot (export/import round-trip,
  // escaping, tolerance, validation).
  {
    CHECK(sb::gui::escape_config_value("a=b\\c") == "a\\=b\\\\c");
    sb::gui::AppModel m;
    const std::string snap = m.export_config_text();
    CHECK(snap.rfind("seriesbridge-gui-config 1\n", 0) == 0);
    CHECK(snap.find("settings.present=on\n") != std::string::npos);
    CHECK(snap.find("graphics.render_w=1280\n") != std::string::npos);
    CHECK(snap.find("graphics.preset=quality\n") != std::string::npos);
    CHECK(snap.find("display.mode=Borderless\n") != std::string::npos);
    CHECK(snap.find("profile_count=0\n") != std::string::npos);
    // Untouched defaults reimport cleanly with no warnings.
    auto rt = m.import_config_text(snap);
    CHECK(rt.ok() && rt.value().warnings.empty());
    CHECK(rt.value().profiles_applied == 0);
    // Custom values incl. escaping round-trip; profile included.
    sb::gui::Settings cs;
    cs.data_root = "D:/r=o\\ot\nnew";
    cs.present = "off";
    cs.frame_cap_us = 16667;
    m.set_data_root(cs.data_root);
    m.set_present(cs.present);
    m.set_frame_cap_us(cs.frame_cap_us);
    sb::gui::GraphicsConfig cg;
    cg.render_w = 1600;
    cg.render_h = 900;
    cg.output_w = 1920;
    cg.output_h = 1080;
    cg.preset = sb::gui::FsrPreset::Balanced;
    m.set_graphics(cg);
    sb::gui::DisplayConfig cd = sb::gui::default_display();
    cd.mode = sb::gui::WindowMode::Windowed;
    cd.monitor = "m=1";
    cd.fallback = "safe\\mode";
    cd.ui_scale = 1.25;
    m.set_display(cd);
    sb::gui::TitleEntry te;
    te.root = "C:/t=1\\x";
    CHECK(m.add_title(te));
    CHECK(m.set_title_profile(te.root, cg, cd));
    const std::string snap2 = m.export_config_text();
    sb::gui::AppModel m2;
    sb::gui::TitleEntry te2;
    te2.root = te.root;
    CHECK(m2.add_title(te2));
    auto imp = m2.import_config_text(snap2);
    CHECK(imp.ok());
    CHECK(imp.value().warnings.empty());
    CHECK(imp.value().profiles_applied == 1);
    CHECK(imp.value().profiles_skipped == 0);
    CHECK(m2.settings().data_root == cs.data_root);
    CHECK(m2.settings().present == "off");
    CHECK(m2.settings().frame_cap_us == 16667);
    CHECK(m2.graphics().render_w == 1600);
    CHECK(m2.graphics().preset == sb::gui::FsrPreset::Balanced);
    CHECK(m2.display().mode == sb::gui::WindowMode::Windowed);
    CHECK(m2.display().monitor == "m=1");
    CHECK(m2.display().fallback == "safe\\mode");
    CHECK(m2.display().ui_scale == 1.25);
    CHECK(m2.profile_for(te.root).has_value());
    // Replace-wholesale: an empty-profile snapshot clears profiles.
    sb::gui::AppModel m3;
    CHECK(m3.import_config_text(snap).ok());
    CHECK(!m3.profile_for(te.root).has_value());
    // Tolerance: unknown keys, comments, malformed lines, duplicates.
    std::string tolerant = snap;
    tolerant += "future.new_thing=42\n# a comment\nno-equals-here\n";
    tolerant += "settings.present=off\nsettings.present=on\n";
    sb::gui::AppModel m4;
    auto tol = m4.import_config_text(tolerant);
    CHECK(tol.ok());
    CHECK(m4.settings().present == "on");  // last duplicate wins
    CHECK(tol.value().warnings.size() == 3);  // unknown + malformed + dup
    // Hard failures: nothing is applied.
    CHECK(!m4.import_config_text("").ok());
    CHECK(!m4.import_config_text("garbage\nsettings.present=off\n").ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 2\n").ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config x\n").ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\nsettings."
                                 "present=maybe\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ndisplay."
                                 "mode=Hyper\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ngraphics."
                                 "render_w=12a\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ngraphics."
                                 "render_w=99999999999\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ndisplay."
                                 "vsync=2\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ndisplay."
                                 "ui_scale=abc\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\nsettings."
                                 "data_root=bad\\q\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ngraphics."
                                 "render_w=0\n")
               .ok());
    CHECK(!m4.import_config_text("seriesbridge-gui-config 1\ndisplay."
                                 "dynamic_res=1\n")
               .ok());  // later milestone: refused, not silent
    CHECK(m4.settings().present == "on");  // failed import changed nothing
    // Unknown-root profiles skip with a warning; rootless slots too.
    std::string orphan = snap;
    orphan += "profile_count=2\nprofile.0.root=Nope\nprofile.1.root=\n";
    sb::gui::AppModel m5;
    auto orp = m5.import_config_text(orphan);
    CHECK(orp.ok());
    CHECK(orp.value().profiles_applied == 0);
    CHECK(orp.value().profiles_skipped == 2);
    CHECK(orp.value().warnings.size() == 2);
    // Keys past profile_count are ignored with a warning.
    std::string extra = snap;
    extra += "profile_count=0\nprofile.0.root=X\n";
    sb::gui::AppModel m6;
    auto ext = m6.import_config_text(extra);
    CHECK(ext.ok() && ext.value().warnings.size() == 1);
  }
  std::printf("test_gui: PASS\n");
  return 0;
}
