#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace geode::prelude;

static double num(char const* key) { return Mod::get()->getSettingValue<double>(key); }
static std::string str(char const* key) { return Mod::get()->getSettingValue<std::string>(key); }

static std::set<int> usedGroups(LevelEditorLayer* lel) {
    std::set<int> used;
    for (auto obj : CCArrayExt<GameObject*>(lel->m_objects)) {
        if (obj->m_groups) {
            for (int i = 0; i < obj->m_groupCount; i++) used.insert(obj->m_groups->at(i));
        }
        if (auto trigger = typeinfo_cast<EffectGameObject*>(obj)) {
            used.insert(trigger->m_targetGroupID);
            used.insert(trigger->m_centerGroupID);
        }
    }
    return used;
}

static int freeGroup(std::set<int>& used) {
    for (int id = 1; id < 9999; id++) {
        if (used.insert(id).second) return id;
    }
    return 0;
}

class $modify(DynamicEditorUI, EditorUI) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;

        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setID("menu"_spr);

        auto apply = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("DYN"), this, menu_selector(DynamicEditorUI::onDynamic));
        apply->setPosition({35.f, win.height / 2 + 45.f});
        auto settings = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("SET"), this, menu_selector(DynamicEditorUI::onDynSettings));
        settings->setPosition({35.f, win.height / 2 + 10.f});

        menu->addChild(apply);
        menu->addChild(settings);
        this->addChild(menu, 100);
        return true;
    }

    void onDynSettings(CCObject*) {
        openSettingsPopup(Mod::get());
    }

    void onDynamic(CCObject*) {
        auto selected = this->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            FLAlertLayer::create("Auto Dynamic", "Select a structure first.", "OK")->show();
            return;
        }

        std::vector<GameObject*> objects;
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        for (auto obj : CCArrayExt<GameObject*>(selected)) {
            // 2 free slots: target group + center group
            if (obj->m_groupCount > 8) continue;
            objects.push_back(obj);
            minX = std::min(minX, obj->getPositionX());
            maxX = std::max(maxX, obj->getPositionX());
            minY = std::min(minY, obj->getPositionY());
            maxY = std::max(maxY, obj->getPositionY());
        }
        if (objects.empty()) return;

        auto from = str("from");
        double dist = num("distance") * 30.0;
        double dx = from == "left" ? -dist : from == "right" ? dist : 0.0;
        double dy = from == "bottom" ? -dist : from == "top" ? dist : 0.0;
        double rotate = num("rotate");
        double scale = num("scale");
        bool doMove = dx != 0.0 || dy != 0.0;
        bool doRotate = std::abs(rotate) > 0.01;
        bool doScale = std::abs(scale - 1.0) > 0.01;
        if (!doMove && !doRotate && !doScale) {
            FLAlertLayer::create("Auto Dynamic", "All effects are off. Check settings.", "OK")->show();
            return;
        }

        auto used = usedGroups(m_editorLayer);
        int target = freeGroup(used);
        int center = (doRotate || doScale) ? freeGroup(used) : 0;
        if (!target || ((doRotate || doScale) && !center)) {
            FLAlertLayer::create("Auto Dynamic", "No free group IDs.", "OK")->show();
            return;
        }

        // the object closest to the middle becomes the rotate/scale pivot
        CCPoint middle = {(minX + maxX) / 2, (minY + maxY) / 2};
        auto pivot = *std::min_element(objects.begin(), objects.end(), [&](auto a, auto b) {
            return ccpDistance(a->getPosition(), middle) < ccpDistance(b->getPosition(), middle);
        });

        for (auto obj : objects) {
            obj->addToGroup(target);
            m_editorLayer->addToGroup(obj, target, false);
        }
        if (center) {
            pivot->addToGroup(center);
            m_editorLayer->addToGroup(pivot, center, false);
        }

        std::map<std::string, int> easings = {
            {"none", 0}, {"ease in", 2}, {"ease out", 3}, {"elastic out", 6},
            {"bounce out", 9}, {"expo out", 12}, {"back out", 18}
        };
        int easing = easings[str("easing")];
        double duration = num("duration");

        std::string triggers;
        int row = 0;
        // sign: +1 = hidden state, -1 = normal state
        auto add = [&](double x, double time, int ease, int sign) {
            auto base = [&](int id) {
                double y = maxY - 90.f + 60.f + 30.f * (row++ % 9);
                return fmt::format("1,{},2,{},3,{},10,{},30,{},85,2,51,{},155,1", id, x, y, time, ease, target);
            };
            if (doMove) {
                triggers += base(901) + fmt::format(",28,{},29,{};", dx * sign, dy * sign);
            }
            if (doRotate) {
                triggers += base(1346) + fmt::format(",71,{},68,{};", center, rotate * sign);
            }
            if (doScale) {
                double factor = sign > 0 ? scale : 1.0 / scale;
                triggers += base(2067) + fmt::format(",71,{},150,{},151,{};", center, factor, factor);
            }
        };

        double showX = std::max(30.0, minX - num("lead") * 30.0);
        add(0.0, 0.0, 0, 1);                  // instantly hide at level start
        add(showX, duration, easing, -1);     // appear
        if (Mod::get()->getSettingValue<bool>("return")) {
            double hideX = std::max(showX + 30.0, maxX + num("trail") * 30.0);
            add(hideX, duration, easing, 1);  // hide again
        }

        m_editorLayer->createObjectsFromString(triggers, false, false);
        Notification::create(fmt::format("Dynamic added: group {}", target), NotificationIcon::Success)->show();
    }
};
