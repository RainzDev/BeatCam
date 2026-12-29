#include "main.hpp"
#include "spectator.hpp"
#include "grab_pass.hpp"
#include "UI/ui.hpp"
#include "config.hpp"

#include "scotland2/modloader.h"
#include "beatsaber-hook/api.hpp"
#include "metacore/unity.hpp"

#include "bsml/BSML.hpp"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    logger.info("Completed setup!");
}

extern "C" __attribute__((visibility("default"))) void late_load() noexcept {
    i2c::functions::initialize();
    getConfig().Init(modInfo);
    BeatCam::Spectator::installRotationTracking();
    BeatCam::GrabPass::install();
    MetaCore::Engine::ScheduleOnUpdate(BeatCam::Spectator::update);
    BSML::Init();
    // Parameters: (title, method, show ok/cancel buttons)
    BSML::Register::RegisterSettingsMenu("BeatCam", DidActivate, false);
    logger.info("Completed load!");
}
