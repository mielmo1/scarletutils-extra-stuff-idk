// Moving wave gap spam (GD 2.209 / Geode 6.2.0)
// - Finds nearest block/hazard above and below the wave, steers to midpoint, and spams.
// - Swift-clicks Pink Dash Orbs (1751), Blue Orbs (84), and Green Orbs (1022) via collision hook.
// - Built-in Maintain Gravity via PlayerObject::flipGravity hook so portals/orbs never flip the wave.

#include <algorithm>
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include "../updater/updater.hpp"

using namespace geode::prelude;

bool gapSpam = false;
double gapSpamThreshold = 5.0;  // half-height of the spam band, in units
double gapSpamOffset = 6.0;     // positive moves the target up
double gapSpamLookahead = 45.0; // how far ahead to scan (30 = one block)

static bool pendingOrbClickP1 = false;
static bool pendingOrbClickP2 = false;
static bool releaseOrbClickP1 = false;
static bool releaseOrbClickP2 = false;

class $modify(GapSpamPlayerHook, PlayerObject) {
    // Built-in Maintain Gravity: block any gravity flip (portals, blue/green/pink dash orbs) while wave gap spam is active
    void flipGravity(bool p0, bool p1) {
        if (gapSpam && this->m_isDart && !this->m_isDead) {
            return;
        }
        PlayerObject::flipGravity(p0, p1);
    }

    // Detect exact engine collision with Pink Dash Orb (1751), Blue Orb (84), or Green Orb (1022)
    void collidedWithObject(float dt, GameObject* obj, cocos2d::CCRect rect, bool skipCheck) {
        PlayerObject::collidedWithObject(dt, obj, rect, skipCheck);

        if (!gapSpam || !this->m_isDart || this->m_isDead || !obj) return;

        int id = obj->m_objectID;
        if (id == 1751 || id == 84 || id == 1022) {
            auto ring = typeinfo_cast<RingObject*>(obj);
            if (ring && ring->m_hasBeenActivated) return;

            auto bgl = GJBaseGameLayer::get();
            if (!bgl) return;

            if (this == bgl->m_player1) {
                pendingOrbClickP1 = true;
            } else if (this == bgl->m_player2) {
                pendingOrbClickP2 = true;
            }
        }
    }
};

static void gapSpamTick(
    GJBaseGameLayer* bgl,
    PlayerObject* player,
    bool buttonSide,
    bool& pendingOrbClick,
    bool& releaseOrbClick
) {
    if (!player || !player->m_isDart || player->m_isDead) {
        pendingOrbClick = false;
        releaseOrbClick = false;
        return;
    }

    bool holding = player->m_holdingButtons[1];

    // Step 2 of swift click: release on the tick immediately after pressing the orb
    if (releaseOrbClick) {
        releaseOrbClick = false;
        if (holding) {
            bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
        }
        return;
    }

    // Step 1 of swift click: orb was touched during collision check; press now and schedule release
    if (pendingOrbClick) {
        pendingOrbClick = false;
        if (holding) {
            // Release first if already holding so next tick registers a fresh click
            bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
            pendingOrbClick = true;
        } else {
            bgl->queueButton((int)PlayerButton::Jump, true, buttonSide, 0.0);
            releaseOrbClick = true;
        }
        return;
    }

    auto pos = player->getPosition();
    float left = pos.x - 5.f;
    float right = pos.x + static_cast<float>(gapSpamLookahead);
    float floor = -1.0e9f, ceiling = 1.0e9f;
    bool hasFloor = false, hasCeiling = false;

    for (auto obj : CCArrayExt<GameObject*>(bgl->m_objects)) {
        auto type = obj->m_objectType;
        if (type != GameObjectType::Solid && type != GameObjectType::Hazard) continue;
        if (obj->m_isGroupDisabled) continue;
        if (std::abs(obj->getPositionX() - pos.x) > gapSpamLookahead + 300.0) continue;

        auto rect = obj->getObjectRect();
        if (rect.getMaxX() < left || rect.getMinX() > right) continue;

        if (rect.getMidY() < pos.y) {
            floor = std::max(floor, rect.getMaxY());
            hasFloor = true;
        } else {
            ceiling = std::min(ceiling, rect.getMinY());
            hasCeiling = true;
        }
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
            pendingOrbClickP1 = false;
            pendingOrbClickP2 = false;
            releaseOrbClickP1 = false;
            releaseOrbClickP2 = false;
            return;
        }

        bool flip = GameManager::sharedState()->getGameVariable(GameVar::Flip2PlayerControls);
        gapSpamTick(bgl, bgl->m_player1, flip, pendingOrbClickP1, releaseOrbClickP1);
        if (bgl->m_gameState.m_isDualMode)
            gapSpamTick(bgl, bgl->m_player2, !flip, pendingOrbClickP2, releaseOrbClickP2);
    });
}
