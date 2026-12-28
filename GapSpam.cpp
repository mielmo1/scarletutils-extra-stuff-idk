// Moving wave gap spam: finds the nearest block/hazard above and below the wave
// every tick, then steers toward the midpoint and spams while close to it.
// Swift-clicks Pink Dash (1751), Blue (84), and Green (1022) orbs, and maintains gravity.
#include <algorithm>
#include <Geode/Geode.hpp>
#include "../updater/updater.hpp"

using namespace geode::prelude;

bool gapSpam = false;
double gapSpamThreshold = 5.0;  // half-height of the spam band, in units
double gapSpamOffset = 6.0;     // positive moves the target up
double gapSpamLookahead = 45.0; // how far ahead to scan (30 = one block)

static bool lastGravityP1 = false;
static bool lastGravityP2 = false;
static bool initializedP1 = false;
static bool initializedP2 = false;

static void gapSpamTick(GJBaseGameLayer* bgl, PlayerObject* player, bool buttonSide, bool& lastGravity, bool& initialized) {
    if (!player || player->m_isDead) return;

    auto pos = player->getPosition();

    // Reset tracked gravity at the start of a run/attempt
    if (!initialized || pos.x <= 5.f) {
        lastGravity = player->m_isUpsideDown;
        initialized = true;
    }

    if (!player->m_isDart) {
        lastGravity = player->m_isUpsideDown;
        return;
    }

    // Built-in Maintain Gravity: prevent gravity portals or orbs from flipping the wave
    if (player->m_isUpsideDown != lastGravity) {
        player->flipGravity(lastGravity, true);
    }

    auto playerRect = player->getObjectRect();
    float left = pos.x - 5.f;
    float right = pos.x + static_cast<float>(gapSpamLookahead);
    float floor = -1.0e9f, ceiling = 1.0e9f;
    bool hasFloor = false, hasCeiling = false;
    bool hitTargetOrb = false;

    for (auto obj : CCArrayExt<GameObject*>(bgl->m_objects)) {
        if (obj->m_isGroupDisabled) continue;
        // cheap reject before computing the hitbox
        if (std::abs(obj->getPositionX() - pos.x) > gapSpamLookahead + 300.0) continue;

        auto rect = obj->getObjectRect();

        // Check for Pink Dash (1751), Blue (84), or Green (1022) orbs overlapping the player's hitbox
        int id = obj->m_objectID;
        if (id == 1751 || id == 84 || id == 1022) {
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

    bool holding = player->m_holdingButtons[1];

    // Swift-click Pink Dash (1751), Blue (84), or Green (1022) orb and immediately release
    if (hitTargetOrb) {
        if (holding) {
            bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
        }
        bgl->queueButton((int)PlayerButton::Jump, true, buttonSide, 0.0);
        bgl->queueButton((int)PlayerButton::Jump, false, buttonSide, 0.0);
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
            initializedP1 = false;
            initializedP2 = false;
            return;
        }

        bool flip = GameManager::sharedState()->getGameVariable(GameVar::Flip2PlayerControls);
        gapSpamTick(bgl, bgl->m_player1, flip, lastGravityP1, initializedP1);
        if (bgl->m_gameState.m_isDualMode)
            gapSpamTick(bgl, bgl->m_player2, !flip, lastGravityP2, initializedP2);
    });
}
