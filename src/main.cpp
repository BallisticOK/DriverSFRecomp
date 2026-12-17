// DriverSFRecomp - ReXGlue Recompiled Project
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <rex/app/title_app.h>
#include <rex/gpu/graphics_system.h>
#include <rex/filesystem/file_system.h>
#include <rex/kernel/module.h>
#include <rex/kernel/object/module_object.h>
#include <rex/kernel/object/object_table.h>
#include <rex/path_settings.h>
#include <rex/settings_registry.h>
#include <rex/logging/logger.h>
#include "generated/default/DriverSFRecomp_init.h"
#include "lan_options.h"
#include "native_menu_probe.h"
#include "native_menu_settings.h"

class DriversfrecompApp : public rex::app::TitleApp {
 public:
  DriversfrecompApp() : TitleApp("DriverSFRecomp", GetRecompiledModule()) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    driversf::RegisterLanOptions(settings);
    return TitleApp::OnConfigure(settings);
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    // Developer-only, read-only discovery of callbacks in the loaded title.
    if (const char* probe = std::getenv("DRIVERSF_NATIVE_MENU_PROBE");
        probe && std::string_view(probe) == "1") {
      driversf::ProbeNativeMenu(title);
    }
    if (const char* test = std::getenv("DRIVERSF_NATIVE_MENU_SELFTEST");
        test && std::string_view(test) == "1") {
      if (driversf::NativeMenuSelfTest(title)) {
        REXLOG_INFO("NativeMenu self-test: passed");
      } else {
        REXLOG_ERROR("NativeMenu self-test: failed");
      }
    }
    return TitleApp::OnTitleLaunch(title);
  }

  void OnRun() override {
    // PC options belong in the original title menu once its callbacks are mapped.
    // Disable the SDK settings hotkey even when launched outside our launcher.
    auto& settings = REX_SETTINGS();
    if (auto bind = settings.Find("ui.bind.settings"); bind) {
      if (auto disabled = settings.SetText(rex::SettingLayer::kRuntime, "ui.bind.settings", "");
          disabled && (*bind)->GetText().empty()) {
        REXLOG_INFO("DriverSF: SDK settings hotkey disabled");
      } else {
        REXLOG_WARN("DriverSF: unable to disable SDK settings hotkey");
      }
    }
    auto& fs = GetTitleRuntime().GetFileSystem();
    const auto root = REX_PATHS().user_root.Get() / "driver-sf-cache";
    // The title switches the cache: symbolic link between these two device names.
    // Keep each partition separate and outside the read-only game source.
    for (const auto* name : {"cache0", "cache1"}) {
      std::error_code ec;
      const auto partition = root / name;
      std::filesystem::create_directories(partition, ec);
      if (ec) {
        std::fprintf(stderr, "DriverSF: cache directory: %s\n", ec.message().c_str());
        continue;
      }
      rex::filesystem::MountEntry entry;
      entry.path = std::string("\\Device\\") + name;
      entry.source = partition;
      entry.flags = rex::filesystem::MountFlags::kWritable;
      auto result = fs.Mount(entry);
      if (!result) {
        std::fprintf(stderr, "DriverSF: cache mount: %s\n", result.error().GetDescription().c_str());
      }
    }
    if (auto link = fs.Link("cache:", "\\Device\\cache0"); !link) {
      std::fprintf(stderr, "DriverSF: initial cache link: %s\n", link.error().GetDescription().c_str());
    }
    // The app owns graphics until after OnRun returns. Join the sampler before
    // that boundary, including when the base run loop exits on shutdown.
    std::jthread telemetry;
    if (const char* enabled = std::getenv("DRIVERSF_FRAME_TELEMETRY");
        enabled && std::string_view(enabled) == "1") {
      if (auto* graphics = REX_GRAPHICS()) {
        telemetry = std::jthread([graphics](std::stop_token stop) {
          std::mutex mutex;
          std::condition_variable_any wake;
          std::unique_lock lock(mutex);
          const auto start = std::chrono::steady_clock::now();
          while (!stop.stop_requested()) {
            const auto stats = graphics->GetFrameStats();
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            REXLOG_INFO("Frame telemetry: elapsed_ms={} title_frames={} fps={:.3f} frame_ms={:.3f}",
                        elapsed, stats.frame_count, stats.fps, stats.frame_time_ms);
            wake.wait_for(lock, stop, std::chrono::seconds(1), [] { return false; });
          }
        });
      }
    }
    TitleApp::OnRun();
  }
};

REX_TITLE_APP(DriversfrecompApp)
