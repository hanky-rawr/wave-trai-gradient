#include <Geode/Geode.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/utils/NodeIDs.hpp>
#include <Geode/ui/GeodeUI.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

static CCPoint calculateQuadCornerOffset(CCPoint start, CCPoint end, float width) {
    if (width < 1.0f) {
        return CCPointZero;
    }

    const float angle = std::atan2(end.y - start.y, end.x - start.x) + 1.57079632679f;
    const float halfWidth = width * 0.5f;
    return {std::cos(angle) * halfWidth, std::sin(angle) * halfWidth};
}

class $modify(WaveTrailPlayerObject, PlayerObject) {
    struct Fields {
        bool m_lastStreakBlend = true;
        bool m_hasStreakBlend = false;
    };

    bool init(int player, int ship, GJBaseGameLayer* gameLayer, CCLayer* layer, bool playLayer) {
        if (!PlayerObject::init(player, ship, gameLayer, layer, playLayer)) {
            return false;
        }

        if (!m_waveTrail) {
            log::warn("PlayerObject initialized without a Wave Trail");
            return true;
        }

        if (!m_fields->m_hasStreakBlend) {
            m_fields->m_lastStreakBlend = !m_waveTrail->m_isSolid;
            m_fields->m_hasStreakBlend = true;
        }
        applySolidWave();
        return true;
    }

    void updateStreakBlend(bool blend) {
        m_fields->m_lastStreakBlend = blend;
        m_fields->m_hasStreakBlend = true;
        PlayerObject::updateStreakBlend(blend);
        applySolidWave();
    }

    void refreshSolidWave() {
        if (!m_waveTrail || !m_fields->m_hasStreakBlend) {
            return;
        }

        PlayerObject::updateStreakBlend(m_fields->m_lastStreakBlend);
        applySolidWave();
    }

    void applySolidWave() {
        if (!m_waveTrail || !Mod::get()->getSettingValue<bool>("solid-wave")) {
            return;
        }

        m_waveTrail->m_isSolid = true;
        m_waveTrail->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    }
};

class $modify(HardStreak) {
    void updateStroke(float dt) {
        const bool gradientEnabled = Mod::get()->getSettingValue<bool>("gradient-enabled");
        const bool solidWave = Mod::get()->getSettingValue<bool>("solid-wave");
        const bool glowEnabled = Mod::get()->getSettingValue<bool>("glow-enabled");
        if (solidWave) {
            m_isSolid = true;
            setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        }

        if (!gradientEnabled) {
            HardStreak::updateStroke(dt);
            return;
        }

        if (!m_drawStreak) {
            return;
        }

        clear();
        if (m_pointArray->count() == 0 || getOpacity() == 0) {
            return;
        }

        const unsigned int pointCount = m_pointArray->count();
        const int strokeCount = m_isSolid ? 1 : 2;
        const CCPoint position = getPosition();
        CCPoint adjustedCurrentPoint = m_currentPoint;
        auto* lastNode = static_cast<PointNode*>(m_pointArray->objectAtIndex(pointCount - 1));
        const CCPoint lastPoint = lastNode->m_point;
        const float lastSegmentX = m_currentPoint.x - lastPoint.x;
        const float lastSegmentY = m_currentPoint.y - lastPoint.y;
        const float lastSegmentLength = std::hypot(lastSegmentX, lastSegmentY);
        const float endpointAdjustment = static_cast<float>(
            Mod::get()->getSettingValue<double>("trail-end-adjustment")
        );
        if (lastSegmentLength > 0.0f) {
            const float adjustment = std::max(endpointAdjustment, -lastSegmentLength * 0.9f);
            adjustedCurrentPoint.x += lastSegmentX / lastSegmentLength * adjustment;
            adjustedCurrentPoint.y += lastSegmentY / lastSegmentLength * adjustment;
        }
        const CCPoint currentPoint = adjustedCurrentPoint - position;
        bool isPlayerTwoTrail = false;
        if (auto* playLayer = PlayLayer::get()) {
            isPlayerTwoTrail = playLayer->m_player2
                && playLayer->m_player2->m_waveTrail == this;
        }
        const bool usePlayerTwoColors = isPlayerTwoTrail
            && Mod::get()->getSettingValue<bool>("p2-colors-enabled");
        const bool usePlayerColors = usePlayerTwoColors
            ? Mod::get()->getSettingValue<bool>("p2-use-player-colors")
            : Mod::get()->getSettingValue<bool>("p1-use-player-colors");
        ccColor3B startColor;
        ccColor3B endColor;
        if (usePlayerColors) {
            auto* gameManager = GameManager::get();
            const ccColor3B primaryColor = gameManager->colorForIdx(gameManager->getPlayerColor());
            const ccColor3B secondaryColor = gameManager->colorForIdx(gameManager->getPlayerColor2());
            startColor = usePlayerTwoColors ? secondaryColor : primaryColor;
            endColor = usePlayerTwoColors ? primaryColor : secondaryColor;
        } else {
            startColor = Mod::get()->getSettingValue<ccColor3B>(
                usePlayerTwoColors ? "p2-start-color" : "start-color"
            );
            endColor = Mod::get()->getSettingValue<ccColor3B>(
                usePlayerTwoColors ? "p2-end-color" : "end-color"
            );
        }
        const bool usePlayerTwoGlowColor = isPlayerTwoTrail
            && Mod::get()->getSettingValue<bool>("p2-glow-color-enabled");
        const ccColor3B glowColor = Mod::get()->getSettingValue<ccColor3B>(
            usePlayerTwoGlowColor ? "p2-glow-color" : "glow-color"
        );
        const float globalThickness = static_cast<float>(
            Mod::get()->getSettingValue<double>("trail-thickness")
        );
        const float glowThickness = Mod::get()->getSettingValue<double>("glow-thickness");
        float totalLength = 0.0f;

        for (unsigned int i = 0; i < pointCount; ++i) {
            auto* currentNode = static_cast<PointNode*>(m_pointArray->objectAtIndex(i));
            const CCPoint current = currentNode->m_point;

            CCPoint next;
            if (i + 1 == pointCount) {
                next = adjustedCurrentPoint;
            } else {
                auto* nextNode = static_cast<PointNode*>(m_pointArray->objectAtIndex(i + 1));
                next = nextNode->m_point;
            }

            totalLength += std::hypot(next.x - current.x, next.y - current.y);
        }

        const int passCount = strokeCount + (glowEnabled ? 1 : 0);
        for (int pass = 0; pass < passCount; ++pass) {
            const bool isGlowPass = glowEnabled && pass == 0;
            const int stroke = isGlowPass ? 0 : pass - (glowEnabled ? 1 : 0);
            float traveledLength = 0.0f;

            for (unsigned int i = 0; i < pointCount; ++i) {
                auto* currentNode = static_cast<PointNode*>(m_pointArray->objectAtIndex(i));
                CCPoint current = currentNode->m_point - position;

                CCPoint next;
                if (i + 1 == pointCount) {
                    next = currentPoint;
                } else {
                    auto* nextNode = static_cast<PointNode*>(m_pointArray->objectAtIndex(i + 1));
                    next = nextNode->m_point - position;
                }

                const float segmentLength = std::hypot(next.x - current.x, next.y - current.y);
                if (current == next) {
                    continue;
                }

                if (m_isFlipped) {
                    std::swap(current, next);
                }

                CCPoint points[4]{};
                const float baseWidth = stroke == 0 ? 6.0f : 2.0f;
                const float width = baseWidth * globalThickness
                    * (isGlowPass ? glowThickness : 1.0f)
                    * m_waveSize * m_pulseSize;
                const CCPoint cornerOffset = calculateQuadCornerOffset(current, next, width);
                const float absCornerX = std::fabs(cornerOffset.x);
                const double tangent = std::tanh(std::asinh(absCornerX / (width * 0.5)));
                const float offset = std::fabs(static_cast<float>(tangent) * absCornerX);

                bool adjustLastPoint = false;
                if (i + 1 == pointCount && stroke == 0 && m_isFlipped) {
                    const float dx = current.x - next.x;
                    const float dy = current.y - next.y;
                    if (std::hypot(dx, dy) > 10.0f) {
                        const float value = std::fabs(static_cast<float>(tangent * 4.0));
                        current.x += 4.0f;
                        if (current.y >= next.y) {
                            current.y -= value;
                        } else {
                            current.y += value;
                        }
                    }
                    adjustLastPoint = true;
                }

                CCPoint currentOuter = current;
                CCPoint nextOuter = next;
                currentOuter.x -= absCornerX;
                nextOuter.x += absCornerX;

                if (stroke != 0) {
                    current.x += absCornerX;
                    next.x -= absCornerX;

                    if (nextOuter.y > currentOuter.y) {
                        current.y += offset;
                        next.y -= offset;
                    } else {
                        current.y -= offset;
                        next.y += offset;
                    }
                }

                if (nextOuter.y > currentOuter.y) {
                    currentOuter.y -= offset;
                    nextOuter.y += offset;

                    points[0] = currentOuter - cornerOffset;
                    points[1] = current + cornerOffset;
                    points[2] = (adjustLastPoint ? next : nextOuter) + cornerOffset;
                    points[3] = next - cornerOffset;
                } else {
                    currentOuter.y += offset;
                    nextOuter.y -= offset;

                    points[0] = current - cornerOffset;
                    points[1] = currentOuter + cornerOffset;
                    points[2] = next + cornerOffset;
                    points[3] = (adjustLastPoint ? next : nextOuter) - cornerOffset;
                }

                const float opacity = static_cast<float>(getOpacity()) / 255.0f
                    * (stroke == 0 ? 1.0f : 0.65f);
                const float t = totalLength > 0.0f
                    ? 1.0f - (traveledLength + segmentLength * 0.5f) / totalLength
                    : 0.5f;
                const ccColor4F fillColor = isGlowPass
                    ? ccColor4F{
                        glowColor.r / 255.0f,
                        glowColor.g / 255.0f,
                        glowColor.b / 255.0f,
                        opacity,
                    }
                    : ccColor4F{
                        (startColor.r + (endColor.r - startColor.r) * t) / 255.0f,
                        (startColor.g + (endColor.g - startColor.g) * t) / 255.0f,
                        (startColor.b + (endColor.b - startColor.b) * t) / 255.0f,
                        opacity,
                    };
                const ccColor4F borderColor{0.0f, 0.0f, 0.0f, 0.0f};

                drawPolygon(
                    points,
                    4,
                    fillColor,
                    0.0f,
                    borderColor,
                    cocos2d::BorderAlignment::Outside
                );

                traveledLength += segmentLength;
            }
        }
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        NodeIDs::provideFor(this);

        auto* buttonSprite = CCSprite::create("wave-trail.png"_spr);
        if (!buttonSprite) {
            log::error("Failed to load the Wave Trail Gradient pause button sprite");
            return;
        }
        buttonSprite->setScale(0.345f);

        auto* button = CCMenuItemExt::createSpriteExtra(
            buttonSprite,
            [](CCMenuItemSpriteExtra*) {
                openSettingsPopup(Mod::get());
            }
        );
        if (!button) {
            log::error("Failed to create the Wave Trail Gradient pause button");
            return;
        }

        const auto side = Mod::get()->getSettingValue<std::string>("pause-button-side");
        const char* menuID = side == "Izquierda" ? "left-button-menu" : "right-button-menu";
        auto* mainLayer = this->getChildByID("main-layer");
        auto* menu = mainLayer ? mainLayer->getChildByID(menuID) : nullptr;
        if (!menu) {
            log::error("Failed to find the '{}' menu in PauseLayer's main layer", menuID);
            return;
        }

        menu->addChild(button);
        menu->updateLayout();
    }
};

$on_mod(Loaded) {
    listenForSettingChanges<bool>("solid-wave", [](bool) {
        auto* playLayer = PlayLayer::get();
        if (!playLayer) {
            return;
        }

        if (playLayer->m_player1) {
            static_cast<WaveTrailPlayerObject*>(playLayer->m_player1)->refreshSolidWave();
        }
        if (playLayer->m_player2) {
            static_cast<WaveTrailPlayerObject*>(playLayer->m_player2)->refreshSolidWave();
        }
    });

    log::info("Wave Trail Gradient loaded");
}
