// Moving wave gap spam: finds the nearest block/hazard above and below the wave
// every tick, then steers toward the midpoint and spams while close to it.
// Pulses Pink Dash Orbs (all variants + engine m_touchedRing), Blue (84), and Green (1022) orbs,
// and maintains gravity.
#include <algorithm>
#include <Geode/Geode.hpp>
#include "../updater/updater.hpp"

using namespace geode::prelude;

bool gapSpam = false;
double gapSpamThreshold = 5.0;  // half-height of the spam band, in units
double gapSpamOffset = 6.0;     // positive moves the target up
double gapSpamLookahead = 45.0; // how far ahead to scan (30 = one block)

struct PlayerGapState {
    bool lastGravity = false;
    bool initialized = false;
    bool releaseNextTick = false;
};

static PlayerGapState stateP1;
static PlayerGapState stateP2;

static bool isPinkDashOrb(GameObject* obj) {
    if (!obj) return false;
    int id = obj->m_objectID;
    // 1751 is the standard Pink Dash Orb (gravity-inverting dash ring)
    if (id == 1751) return true;
    // Check DashRing objects that might be rotated/scaled or use dash ring properties
    if (obj->m_objectType == GameObjectType::DashRing && id != 1704) return true;
    return false;
}

static bool isTargetOrb(GameObject* obj) {
    if (!obj) return false;
    int id = obj->m_objectID;
    // Pink Dash Orb (all variants), Blue Orb (84), Green Orb (1022)
    return isPinkDashOrb(obj) || id == 84 || id == 1022;
}

static void gapSpamTick(GJBaseGameLayer* bgl, PlayerObject* player, bool buttonSide, PlayerGapState& state) {
    if (!player || player->m_isDead) return;

    auto pos = player->getPosition();

    // Reset tracked gravity at the start of a run/attempt
    if (!state.initialized || pos.x <= 5.f) {
        state.lastGravity = player->m_isUpsideDown;
        state.initialized = true;
        state.releaseNextTick = false;
    }

    if (!player->m_isDart) {
        state.lastGravity = player->m_isUpsideDown;
        state.releaseNextTick = false;
        return;
    }

    // Built-in Maintain Gravity: prevent gravity portals or orbs from flipping the wave
    if (player->m_isUpsideDown != state.lastGravity) {
        player->flipGravity(state.lastGravity, true);
    }

    bool holding = player->m_holdingButtons[1];

    // Complete the 2-tick swift click by releasing on the tick after pressing the orb
    if (state.releaseNextTick) {
        state.releaseNextTick = false;
        if (holding) {
            bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
        }
        return;
    }

    bool hitTargetOrb = false;

    // 1. Engine-level check: catches rotated, scaled, warped, or trigger-moved Pink Dash Orbs
    if (player->m_touchedRing) {
        auto touched = player->m_touchedRing;
        if (isTargetOrb(touched) && !touched->m_hasBeenActivated) {
            hitTargetOrb = true;
        }
    }

    // Slightly expand hitbox for object scan so fast wave movement doesn't skip a tick
    auto playerRect = player->getObjectRect();
    playerRect.origin.x -= 5.f;
    playerRect.origin.y -= 5.f;
    playerRect.size.width += 10.f;
    playerRect.size.height += 10.f;

    float left = pos.x - 5.f;
    float right = pos.x + static_cast<float>(gapSpamLookahead);
    float floor = -1.0e9f, ceiling = 1.0e9f;
    bool hasFloor = false, hasCeiling = false;

    // 2. Object loop check: catches orbs 1 tick early on fast speed portals + scans floor/ceiling
    for (auto obj : CCArrayExt<GameObject*>(bgl->m_objects)) {
        if (obj->m_isGroupDisabled) continue;
        if (std::abs(obj->getPositionX() - pos.x) > gapSpamLookahead + 300.0) continue;

        auto rect = obj->getObjectRect();

        if (!hitTargetOrb && isTargetOrb(obj)) {
            if (rect.intersectsRect(playerRect)) {
                auto ring = typeinfo_cast<RingObject*>(obj);
                if (!ring || !ring->m_hasBeenActivated) {
                    hitTargetOrb = true;
                }
            }
            continue;
        }

        auto type = obj->m_objectType;
        if (type != GameObjectType::Solid && type != GameObjectType::Hazard) continue;
        if (rect.getMaxX() < left || rect.getMinX() > right) continue;

        if (rect.getMidY() < pos.y) {
            floor = std::max(floor, rect.getMaxY());
            hasFloor = true;
        } else {
            ceiling = std::min(ceiling, rect.getMinY());
            hasCeiling = true;
        }
    }

    // Trigger target orb: if already holding, release first so next tick registers a fresh click;
    // otherwise press now and release on the very next tick.
    if (hitTargetOrb) {
        if (holding) {
            bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
        } else {
            bgl->queueButton((int)PlayerButton::Jump, true, buttonSide, 0.0);
            state.releaseNextTick = true;
        }
        return;
    }

    // needs both sides of a gap, otherwise leave control to you
    if (!hasFloor || !hasCeiling) return;

    float middle = (floor + ceiling) / 2.f + static_cast<float>(gapSpamOffset);
    bool wantHold;
    if (pos.y < middle - gapSpamThreshold) wantHold = !player->m_isUpsideDown;
    else if (pos.y > middle + gapSpamThreshold) wantHold = player->m_isUpsideDown;
    else wantHold = !holding; // inside the band: alternate every tick

    if (wantHold != holding)
        bgl->queueButton((int)PlayerButton::Jump, wantHold, buttonSide, 0.0);
}

$execute {
    ScarletUtils::UpdateHook::preTps([](bool) {
        auto bgl = GJBaseGameLayer::get();
        if (!gapSpam || !bgl || !PlayLayer::get()) {
            stateP1.initialized = false;
            stateP2.initialized = false;
            return;
        }

        bool flip = GameManager::sharedState()->getGameVariable(GameVar::Flip2PlayerControls);
        gapSpamTick(bgl, bgl->m_player1, flip, stateP1);
        if (bgl->m_gameState.m_isDualMode)
            gapSpamTick(bgl, bgl->m_player2, !flip, stateP2);
    });
}
