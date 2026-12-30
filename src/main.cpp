// Adds a button to the pause menu of the editor. It reads a code from the clipboard ("ARMA1:" and then the objects,
// in the same format that the game uses to copy and paste) and puts those objects in the level that is open.
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>

using namespace geode::prelude;

static constexpr std::string_view PREFIX = "ARMA1:";
static constexpr size_t MOST = 40000;

// Only what an object can have: numbers, separators and the letters of base64.
static bool valid(std::string const& objects) {
	return !objects.empty() && std::all_of(objects.begin(), objects.end(), [](unsigned char c) {
		return std::isalnum(c) || c == ',' || c == ';' || c == '.' || c == '-' || c == '_' || c == '=' || c == '|';
	});
}

static void say(char const* text) {
	FLAlertLayer::create("Arma Niveles", text, "OK")->show();
}

class $modify(ArmaPauseLayer, EditorPauseLayer) {
	bool init(LevelEditorLayer* layer) {
		if (!EditorPauseLayer::init(layer)) return false;
		auto size = CCDirector::sharedDirector()->getWinSize();
		auto menu = CCMenu::create();
		menu->setID("menu"_spr);
		menu->setPosition({ size.width / 2, 24.f });
		auto sprite = ButtonSprite::create("Pegar nivel", "goldFont.fnt", "GJ_button_01.png", .8f);
		sprite->setScale(.6f);
		auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ArmaPauseLayer::onPaste));
		button->setID("paste-button"_spr);
		menu->addChild(button);
		menu->setZOrder(10);
		this->addChild(menu);
		return true;
	}

	void onPaste(CCObject*) {
		std::string code = clipboard::read();
		std::erase_if(code, [](unsigned char c) { return std::isspace(c); });
		if (!code.starts_with(PREFIX)) {
			say("No hay ningun codigo copiado. Copia el codigo entero y proba de nuevo.");
			return;
		}
		code.erase(0, PREFIX.size());
		if (!valid(code)) {
			say("El codigo esta cortado o tiene algo raro. Copialo de nuevo.");
			return;
		}
		if (code.back() != ';') code += ';';
		size_t count = std::count(code.begin(), code.end(), ';');
		if (count > MOST) {
			say("El codigo tiene demasiados objetos.");
			return;
		}
		geode::createQuickPopup("Arma Niveles", fmt::format("Se van a agregar <cy>{}</c> objetos a este nivel. Seguir?", count), "No", "Si", [code](auto, bool yes) {
			auto layer = LevelEditorLayer::get();
			if (!yes || !layer) return;
			auto made = layer->createObjectsFromString(code, false, true); // it can be undone
			if (layer->m_editorUI) layer->m_editorUI->updateButtons();
			auto text = fmt::format("Listo: {} objetos.", made ? made->count() : 0);
			Notification::create(text, NotificationIcon::Success)->show();
		});
	}
};
