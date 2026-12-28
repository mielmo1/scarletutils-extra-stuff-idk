// Moving wave gap spam: finds the nearest block/hazard above and below the wave
// every tick, then steers toward the midpoint and spams while close to it.
// Also supports holding Pink Dash Orbs (ID 1751) automatically.
#include <algorithm>
#include <Geode/Geode.hpp>
#include "../updater/updater.hpp"

using namespace geode::prelude;

bool gapSpam = false;
bool gapSpamPinkDash = true;    // automatically click & hold pink dash orbs
double gapSpamThreshold = 5.0;  // half-height of the spam band, in units
double gapSpamOffset = 6.0;     // positive moves the target up
double gapSpamLookahead = 45.0; // how far ahead to scan (30 = one block)

static void gapSpamTick(GJBaseGameLayer* bgl, PlayerObject* player, bool buttonSide) {
    if (!player || !player->m_isDart || player->m_isDead) return;

    auto pos = player->getPosition();
    auto playerRect = player->getObjectRect();
    float left = pos.x - 5.f;
    float right = pos.x + static_cast<float>(gapSpamLookahead);
    float floor = -1.0e9f, ceiling = 1.0e9f;
    bool hasFloor = false, hasCeiling = false;
    bool touchingPinkDash = false;

    for (auto obj : CCArrayExt<GameObject*>(bgl->m_objects)) {
        if (obj->m_isGroupDisabled) continue;
        // cheap reject before computing the hitbox
        if (std::abs(obj->getPositionX() - pos.x) > gapSpamLookahead + 300.0) continue;

        auto rect = obj->getObjectRect();

        // Check for Pink Dash Orb (ID 1751) overlapping the player's hitbox
        if (gapSpamPinkDash && obj->m_objectID == 1751) {
            if (rect.intersectsRect(playerRect)) {
                touchingPinkDash = true;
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

    // If touching a pink dash orb or currently dashing, force hold so the dash doesn't cancel
    if (gapSpamPinkDash && (touchingPinkDash || player->m_isDashing)) {
        if (!holding) {
            bgl->queueButton((int)PlayerButton::Jump, true, buttonSide, 0.0);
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
        if (!gapSpam || !bgl || !PlayLayer::get()) return;

        bool flip = GameManager::sharedState()->getGameVariable(GameVar::Flip2PlayerControls);
        gapSpamTick(bgl, bgl->m_player1, flip);
        if (bgl->m_gameState.m_isDualMode) gapSpamTick(bgl, bgl->m_player2, !flip);
    });
}
