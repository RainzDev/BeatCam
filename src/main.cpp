#include "main.hpp"
#include "spectator.hpp"
#include "grab_pass.hpp"
#include "UI/ui.hpp"
#include "config.hpp"

#include "scotland2/shared/modloader.h"
#include "beatsaber-hook/shared/utils/il2cpp-functions.hpp"
#include "metacore/shared/unity.hpp"

#include "bsml/shared/BSML.hpp"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    logger.info("Completed setup!");
}

extern "C" __attribute__((visibility("default"))) void late_load() noexcept {
    il2cpp_functions::Init();
    getConfig().Init(modInfo);
    BeatCam::Spectator::installRotationTracking();
    BeatCam::GrabPass::install();
    MetaCore::Engine::ScheduleOnUpdate(BeatCam::Spectator::update);
    BSML::Init();
    // Parameters: (title, method, show ok/cancel buttons)
    BSML::Register::RegisterSettingsMenu("BeatCam", DidActivate, false);
    logger.info("Completed load!");
}
