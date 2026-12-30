// 1) A button in the main menu that downloads the level of niveles/nivel.json, makes a new level with it and gets its song.
// 2) A button in the pause menu of the editor: reads a code from the clipboard ("ARMA1:" and then the objects,
// in the same format that the game uses to copy and paste) and puts those objects in the level that is open.
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/binding/EditLevelLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/MusicDownloadDelegate.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>

#include <chrono>
#include <ctime>

using namespace geode::prelude;

static constexpr std::string_view PREFIX = "ARMA1:";
static constexpr size_t MOST = 40000;
static constexpr auto LEVEL_URL = "https://raw.githubusercontent.com/natymorita86-creator/gd-mod/main/niveles/nivel.json";
static constexpr size_t LEVEL_MOST = 24 * 1024 * 1024;

// Only what an object can have: numbers, separators and the letters of base64.
static bool valid(std::string const& objects) {
	return !objects.empty() && std::all_of(objects.begin(), objects.end(), [](unsigned char c) {
		return std::isalnum(c) || c == ',' || c == ';' || c == '.' || c == '-' || c == '_' || c == '=' || c == '|';
	});
}

static void say(char const* text) {
	FLAlertLayer::create("Arma Niveles", text, "OK")->show();
}

// Gets the song from Newgrounds with the downloader of the game itself.
class SongFetch : public MusicDownloadDelegate {
	int m_wanted = 0;
public:
	static SongFetch* get() { static SongFetch it; return &it; }
	void start(int id) {
		auto music = MusicDownloadManager::sharedState();
		if (id <= 0 || music->isSongDownloaded(id)) return;
		if (m_wanted == 0) music->addMusicDownloadDelegate(this);
		m_wanted = id;
		Notification::create("Bajando la cancion...", NotificationIcon::Loading, 2.f)->show();
		if (music->getSongInfoObject(id)) music->downloadSong(id);
		else music->getSongInfo(id, true);
	}
	void loadSongInfoFinished(SongInfoObject* info) override {
		if (!info || m_wanted == 0) return;
		auto music = MusicDownloadManager::sharedState();
		if (music->getSongInfoObject(m_wanted) && !music->isSongDownloaded(m_wanted)) music->downloadSong(m_wanted);
	}
	void loadSongInfoFailed(int id, GJSongError) override { this->failed(id); }
	void downloadSongFailed(int id, GJSongError) override { this->failed(id); }
	void downloadSongFinished(int id) override {
		if (id != m_wanted) return;
		this->stop();
		Notification::create("Cancion lista. A jugar!", NotificationIcon::Success, 3.f)->show();
	}
private:
	void failed(int id) {
		if (id != m_wanted) return;
		this->stop();
		say("El nivel esta bien, pero la cancion no se pudo bajar. Toca <cy>Bajar nivel</c> otra vez mas tarde.");
	}
	void stop() {
		m_wanted = 0;
		// out of the list later: the game is going through it right now
		Loader::get()->queueInMainThread([this] { if (m_wanted == 0) MusicDownloadManager::sharedState()->removeMusicDownloadDelegate(this); });
	}
};

static bool s_busy = false;

static void openLevel(web::WebResponse const& response) {
	if (!response.ok()) {
		say("No se pudo bajar el nivel. Fijate si tenes internet y proba de nuevo.");
		return;
	}
	auto parsed = response.json();
	if (!parsed) {
		say("El nivel llego cortado. Proba de nuevo.");
		return;
	}
	auto data = std::move(parsed).unwrap();
	auto name = data["nombre"].asString().unwrapOr("");
	auto code = data["nivel"].asString().unwrapOr("");
	auto song = static_cast<int>(data["cancion"].asInt().unwrapOr(0));
	auto count = static_cast<int>(data["objetos"].asInt().unwrapOr(0));
	bool clean = std::all_of(code.begin(), code.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_' || c == '='; });
	bool goodName = !name.empty() && name.size() <= 20 && std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == ' '; });
	if (!code.starts_with("H4sI") || code.size() > LEVEL_MOST || !clean || !goodName || count <= 0) {
		say("El nivel llego con algo raro, no lo cargo. Avisale a Claude.");
		return;
	}
	auto level = GameLevelManager::sharedState()->createNewLevel();
	if (!level) {
		say("El juego no dejo crear el nivel.");
		return;
	}
	level->m_levelName = name;
	level->m_levelString = code;
	level->m_audioTrack = 0;
	level->m_songID = song;
	level->m_objectCount = count;
	level->m_levelLength = 3;
	CCDirector::sharedDirector()->replaceScene(CCTransitionFade::create(.5f, EditLevelLayer::scene(level)));
	SongFetch::get()->start(song);
}

class $modify(ArmaMenuLayer, MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) return false;
		auto size = CCDirector::sharedDirector()->getWinSize();
		auto menu = CCMenu::create();
		menu->setID("menu"_spr);
		menu->setPosition({ size.width / 2 + 192.f, size.height / 2 + 48.f });
		auto sprite = ButtonSprite::create("Bajar nivel", "goldFont.fnt", "GJ_button_04.png", .8f);
		sprite->setScale(.7f);
		auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ArmaMenuLayer::onLevel));
		button->setID("level-button"_spr);
		menu->addChild(button);
		menu->setZOrder(10);
		this->addChild(menu);
		return true;
	}

	void onLevel(CCObject*) {
		if (s_busy) return;
		s_busy = true;
		Notification::create("Bajando el nivel...", NotificationIcon::Loading, 3.f)->show();
		// the number at the end makes sure that it is the last version and not a stored one
		auto url = fmt::format("{}?t={}", LEVEL_URL, std::time(nullptr));
		async::spawn(web::WebRequest().timeout(std::chrono::seconds(90)).get(std::move(url)), [](web::WebResponse response) {
			s_busy = false;
			openLevel(response);
		});
	}
};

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
