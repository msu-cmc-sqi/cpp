#include <string>
#include <vector>
#include <iostream>
#include <algorithm>
#include <fstream>
#include <random>
#include <limits>

#include "http_client.h"
#include "request_construct.h"
#include "file_reader.h"
#include "config.h"
#include <nlohmann/json.hpp>


using json = nlohmann::json;
using std::string;
using std::vector;
using std::cout;
using std::cin;

string text;

struct Card {
    int id;				//номер
    string question;
    string answer;
    string source;          // "ссылка" на часть текста (цитата)
    std::vector<int> history;	// история оценок
};

std::vector<Card> Deck;

struct DeckMeta {
    string text_path = "!";   // путь к исходному .txt/.md ("!" если пусто)
    string text_name;   // человекочитаемое имя текста
};

DeckMeta Meta;

// Безопасное чтение int с проверкой диапазона
static int ask_int(const string& prompt, int lo, int hi) {
    if (!prompt.empty()) cout << prompt;
    int x;
    while (!(cin >> x) || x < lo || x > hi) {
        cin.clear();
        cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        cout << "Введите число от " << lo << " до " << hi << ": ";
    }
    cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return x;
}


//Карта: json --> Card
static Card card_from_json(const json& j) {
    Card c;
    c.id       = j.value("id", 0);
    c.question = j.value("question", "");
    c.answer   = j.value("answer", "");
    c.source   = j.value("source", "");
    if (j.contains("history") && j["history"].is_array())
        c.history = j["history"].get<vector<int>>();
    return c;
}

//Карта: Card --> json
static json card_to_json(const Card& c) {
    return {
        {"id", c.id},
        {"question", c.question},
        {"answer", c.answer},
        {"source", c.source},
        {"history", c.history}
    };
}

//Колода: Meta & Deck --> Deck.json
static void save_deck(const string& path = "../Deck.json") {
    json j;
    j["text_path"] = Meta.text_path;
    j["text_name"] = Meta.text_name;
    j["cards"] = json::array();
    for (auto& c : Deck) j["cards"].push_back(card_to_json(c));

    std::ofstream f(path, std::ios::trunc);
    if (!f) { cout << "Не могу записать " << path << "\n"; return; }
    f << j.dump(2);
} 

//Колода: Deck.json --> Meta & Deck
//Проверяет, что с Deck.json все впорядке
static void load_deck(const string& path = "../Deck.json") {
    std::ifstream f(path);
    if (!f) {
        cout << "Файл колоды не найден: " << path
             << " (путь отсчитывается от текущей директории).\n";
        return;
    }
	
    json j;
    try {
        f >> j;
    } catch (const json::parse_error& e) {
        cout << "Ошибка парсинга JSON: " << e.what() << "\n";
        return;
    }

    if (!j.is_object() || !j.contains("cards") || !j["cards"].is_array()) {
        cout << "Неправильная структура Deck.json.\n";
        return;
    }

	Meta.text_path = j.value("text_path", "!");
	Meta.text_name = j.value("text_name", "");

	for (const auto& it : j["cards"])
        Deck.push_back(card_from_json(it));
}

//Обнулить Deck.json и Meta и Deck
static void clear_deck_file(const string& path = "Deck.json") {
    Deck.clear();
    Meta.text_path = "!";
    Meta.text_name.clear();
    save_deck(path);   // запишет {"text_path":"!","text_name":"","cards":[]}
}

static void renumbering(){
    int i = 0;
    for(Card& c : Deck){
        ++i;
        c.id = i;
    }
}

//Очистить экран
static void clear_screen() {
    std::cout << "\033[H\033[2J" << std::flush;
}

//=============================== Command Line Interface ===============================

//Обновление текста: стираются карточки, изменяется метаинформация
static void pick_new_text(){
    string path = "!";
    while(true){
        cout << "\nИмя текстового файла (в папке Texts): " << std::endl;
        cout << "(0 - отмена)" << std::endl;
        std::getline(std::cin, path);
        if(path == "0"){return;}
        path = "../Texts/" + path; 
        std::ifstream f(path);
        if (!f) {cout << "Файл не найден: " + path + "\n" ;}
        else {break;}
    }

    cout << "Распаковка текста...\n";

    clear_deck_file();
	Meta.text_path = path;

	text = loadTextFile(Meta.text_path);
	
    //Даем имя тексту
	json request = request_construct_2(text);
	string raw_response_1 = sendHttpRequest(cfg.server_url, request.dump());
	json response_2 = json::parse(raw_response_1);
    json response = content_get_2(response_2);

    Meta.text_name = response.value("title","");
	
}

// Генерируем данное число новых карточек
static void Generate(int Number_cards) {

    cout << "Генерация...\n";
    
    text = loadTextFile(Meta.text_path);
	json request = request_construct_1(text, Number_cards);
	string raw_response_1 = sendHttpRequest(cfg.server_url, request.dump());
	json response_2 = json::parse(raw_response_1);
    json response = content_get_1(response_2);

	const json* arr = nullptr;
	if (response.contains("cards") && response["cards"].is_array())       arr = &response["cards"];
	if (arr)
		for (auto& it : *arr) Deck.push_back(card_from_json(it));

    renumbering();
    save_deck();

    cout << "Сгенерированно! Нажмите Enter...";
    std::string dummy;
    std::getline(cin, dummy);
}

//Список всех карточек
static void list_deck() {
	if(Deck.size() == 0){
		std::cout << "Колода пуста!\n";
		return;
	}

	for (const Card& c : Deck) {
        std::cout << "[" << c.id << "] " << c.question << "\n";
		std::cout << "    -> " << c.answer << "\n";
        std::cout << "    (" << c.source << ")\n";

        if (!c.history.empty()) {
            std::cout << "    оценки:";
            for (int h : c.history) std::cout << " " << h;
            std::cout << "\n";
        }

        std::cout << "\n";
    }
	
}

//Удаление карточек
static void delete_card() {
    if (Deck.empty()) { 
		cout << "Список пуст.\n"; 
		return;
	}
    list_deck();
    int n = ask_int("Номер для удаления (0 — отмена): ", 0, (int)Deck.size());
    if (n == 0) return;
    Deck.erase(Deck.begin() + (n - 1));
    renumbering();
    save_deck();
    cout << "Удалено.\n";
}

static void study_session() {
	if (Deck.empty()) {
        cout << "Колода пуста — нечего повторять.\n";
        cout << "Нажмите Enter...";
        string dummy;
        std::getline(cin, dummy);
        return;
    }

	// Собираем индексы карточек для прохода
    vector<size_t> order(Deck.size());
    for (size_t i = 0; i < Deck.size(); ++i) order[i] = i;

    // Перемешиваем, чтобы порядок не был предсказуемым
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(order.begin(), order.end(), g);
	
	size_t shown = 0;
    long long sum_score = 0;

    for (size_t idx : order) {
        Card& c = Deck[idx];
        clear_screen();

        cout << "Карточка " << (shown + 1) << " из " << Deck.size() << "\n";
        cout << "----------------------------------------\n";
        cout << "Вопрос: " << c.question << "\n";
        if (!c.source.empty())
            cout << "Источник: " << c.source << "\n";
        cout << "----------------------------------------\n";
        cout << "Нажмите Enter, чтобы увидеть ответ...";
        string dummy;
        std::getline(cin, dummy);

        cout << "\nОтвет: " << c.answer << "\n\n";

        // Пользователь оценивает себя
        int score = ask_int(
            "Оцените ваш ответ (1 — не помню ... 5 — отлично, 0 — прервать сессию): ",
            0, 5);

        if (score == 0) {
            cout << "\nСессия прервана.\n";
            break;
        }

        c.history.push_back(score);
        sum_score += score;
        ++shown;
    }
}

	

int main(){
	load_deck();
    loadConfig("../config.json");
	
	while(true){
		clear_screen();
		cout << "FLESH CARDS: Тарабрин Василий 323\n";
		if (Meta.text_path.empty())
            std::cout << "Текст: не выбран\n";
        else
            std::cout << "Текст: \"" << Meta.text_name << "\" (" << Meta.text_path << ")\n";
		
        if(Meta.text_path == "!"){
            pick_new_text();
            continue;
        }


		cout << "Карточек: " << Deck.size() << "\n";
        cout << "1 Сменить текст\n";
        cout << "2 Генерация\n";
        cout << "3 Список / удаление\n";
        cout << "4 Учебная сессия\n";
        cout << "0 Выход\n> ";

		int c = ask_int("", 0, 5);
		switch(c){
			case 1:
                pick_new_text();
                break;

            case 2: {
				int Number_cards = ask_int("Сколько новых карточек сгенерировать? \n", 0, 100);
                Generate(Number_cards);
				break;
            }
            case 3: {
				while(c != 0){
					clear_screen();
					cout << "1. Показать список карточек\n";
					cout << "2. Удалить карточку\n";
					cout << "0. Назад\n";
					c = ask_int("", 0, 2);
					if(c == 1) list_deck();
					else if(c == 2) delete_card();

                    if(c != 0){
                        cout << "Нажмите Enter...";
					    std::string dummy;
					    std::getline(cin, dummy);
                    }
				}
                break;
            }
            case 4: {
				study_session(); 
				break;
			}
            case 0: {
				save_deck(); 
				return 0;
			}
			
		}
		
		
	}
		
}
