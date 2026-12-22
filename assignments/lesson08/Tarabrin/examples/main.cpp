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
#include "source_check.h"
#include "text_utils.h"
#include "schedule.h"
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
    string next_review;     // дата следующего показа YYYY-MM-DD (пусто — пора повторить)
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


// Проверяет, дублируют ли две карточки друг друга по смыслу
// (сравнение без учёта регистра, пробелов и пунктуации).
static bool cards_duplicate(const Card& a, const Card& b) {
    return contentsDuplicate(a.question, a.answer, a.source,
                             b.question, b.answer, b.source);
}

//Карта: json --> Card
static Card card_from_json(const json& j) {
    Card c;
    c.id       = j.value("id", 0);
    c.question = j.value("question", "");
    c.answer   = j.value("answer", "");
    if (j.contains("source") && j["source"].is_string())
        c.source = j["source"].get<string>();
    if (j.contains("history") && j["history"].is_array())
        c.history = j["history"].get<vector<int>>();
    if (j.contains("next_review") && j["next_review"].is_string())
        c.next_review = j["next_review"].get<string>();
    return c;
}

//Карта: Card --> json
static json card_to_json(const Card& c) {
    return {
        {"id", c.id},
        {"question", c.question},
        {"answer", c.answer},
        {"source", c.source},
        {"history", c.history},
        {"next_review", c.next_review}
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

	for (const auto& it : j["cards"]) {
        Card c = card_from_json(it);
        bool duplicate = false;
        for (Card& existing : Deck) {
            if (cards_duplicate(existing, c)) {
                existing.history.insert(existing.history.end(),
                                        c.history.begin(), c.history.end());
                duplicate = true;
                break;
            }
        }
        if (!duplicate) Deck.push_back(c);
    }

    // Убираем дубликаты, если они уже были в файле колоды.
    if (Deck.size() != j["cards"].size()) {
        int i = 0;
        for (Card& c : Deck) c.id = ++i;
        save_deck(path);
    }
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

// ============================== Расписание повторений ==============================

static bool is_due_today(const Card& c) {
    return isDueOn(c.next_review, todayDate());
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

// Проверяет, есть ли в колоде дубликат карточки (с учётом нормализации текста)
static bool is_duplicate(const string& question, const string& answer, const string& source) {
    Card candidate;
    candidate.question = question;
    candidate.answer = answer;
    candidate.source = source;
    for (const Card& c : Deck) {
        if (cards_duplicate(c, candidate))
            return true;
    }
    return false;
}

// Редактирование полей карточки (пустой ввод оставляет поле без изменений)
static void edit_card(Card& c) {
    string line;

    cout << "Вопрос [" << c.question << "]: ";
    std::getline(cin, line);
    if (!line.empty()) c.question = line;

    cout << "Ответ [" << c.answer << "]: ";
    std::getline(cin, line);
    if (!line.empty()) c.answer = line;

    cout << "Цитата [" << c.source << "]: ";
    std::getline(cin, line);
    if (!line.empty()) c.source = line;
}

// Генерируем данное число новых карточек
static void Generate(int Number_cards) {
    if (Number_cards <= 0) return;

    cout << "Генерация...\n";
    
    text = loadTextFile(Meta.text_path);
    vector<string> sentences = splitSentences(text);
	json request = request_construct_1(text, Number_cards);
	string raw_response_1 = sendHttpRequest(cfg.server_url, request.dump());
	json response_2 = json::parse(raw_response_1);
    json response = content_get_1(response_2);

	const json* arr = nullptr;
	if (response.contains("cards") && response["cards"].is_array())       arr = &response["cards"];

    int accepted = 0, skipped = 0, duplicates = 0, invalid_source = 0, trimmed = 0;
    vector<Card> generated_seen;

    if (arr) {
        for (auto& it : *arr) {
            Card c = card_from_json(it);

            // Модель возвращает только номер предложения; цитату берём из исходного текста.
            string quote;
            const json source_ref = it.contains("source") ? it["source"] : json();
            if (!resolveSentenceSource(source_ref, sentences, quote)) {
                ++invalid_source;
                cout << "\nКарточка пропущена: неверная ссылка на предложение";
                if (it.contains("source")) cout << " (" << it["source"].dump() << ")";
                cout << ".\nВопрос: " << c.question << "\n";
                continue;
            }
            c.source = quote;

            // Ответ и вопрос не должны превращаться в огромный кусок текста.
            string old_question = c.question;
            string old_answer = c.answer;
            c.question = limitText(c.question, 1, MAX_QUESTION_CHARS);
            c.answer = limitText(c.answer, MAX_ANSWER_SENTENCES, MAX_ANSWER_CHARS);
            if (c.question.empty() || c.answer.empty()) {
                ++invalid_source;
                cout << "\nКарточка пропущена: пустой вопрос или ответ.\n";
                continue;
            }
            if (c.question != old_question || c.answer != old_answer) ++trimmed;

            // Дубликаты и в колоде, и внутри одной пачки от модели.
            bool dup_in_batch = false;
            for (const Card& seen : generated_seen) {
                if (cards_duplicate(seen, c)) {
                    dup_in_batch = true;
                    break;
                }
            }
            generated_seen.push_back(c);

            if (dup_in_batch || is_duplicate(c.question, c.answer, c.source)) {
                ++duplicates;
                cout << "\nДубликат пропущен: " << c.question << "\n";
                continue;
            }

            // Предпросмотр перед сохранением: принять / исправить / пропустить
            while (true) {
                cout << "\n--- Новая карточка ---\n";
                cout << "Вопрос: " << c.question << "\n";
                cout << "Ответ: " << c.answer << "\n";
                cout << "Цитата: " << c.source << "\n";
                cout << "------------------------\n";

                int action = ask_int("1 — принять, 2 — исправить, 3 — пропустить: ", 1, 3);

                if (action == 1) {
                    if (is_duplicate(c.question, c.answer, c.source)) {
                        cout << "Такая карточка уже есть в колоде.\n";
                        continue;
                    }
                    Deck.push_back(c);
                    ++accepted;
                    break;
                } else if (action == 2) {
                    edit_card(c);
                } else {
                    ++skipped;
                    cout << "Карточка пропущена.\n";
                    break;
                }
            }
        }
    }

    renumbering();
    save_deck();

    cout << "\nГотово! Принято: " << accepted
         << ", пропущено: " << skipped
         << ", дубликатов: " << duplicates
         << ", неверных ссылок: " << invalid_source
         << ", сокращено по длине: " << trimmed << "\n";
    cout << "Нажмите Enter...";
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
        std::cout << "    следующий показ: "
                  << (is_due_today(c) ? "сегодня" : c.next_review) << "\n";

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

	// В сессию попадают только карточки, срок показа которых уже наступил.
    vector<size_t> order;
    for (size_t i = 0; i < Deck.size(); ++i) {
        if (is_due_today(Deck[i])) order.push_back(i);
    }

    if (order.empty()) {
        string next_date;
        for (const Card& c : Deck) {
            if (isValidDate(c.next_review) &&
                (next_date.empty() || c.next_review < next_date)) {
                next_date = c.next_review;
            }
        }
        cout << "На сегодня повторять нечего.\n";
        if (!next_date.empty()) cout << "Следующий показ: " << next_date << "\n";
        cout << "Нажмите Enter...";
        string dummy;
        std::getline(cin, dummy);
        return;
    }

    // Перемешиваем, чтобы порядок не был предсказуемым
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(order.begin(), order.end(), g);
	
	size_t shown = 0;
    size_t total = order.size();

    for (size_t idx : order) {
        Card& c = Deck[idx];
        clear_screen();

        cout << "Карточка " << (shown + 1) << " из " << total << "\n";
        cout << "----------------------------------------\n";
        cout << "Вопрос: " << c.question << "\n";
        cout << "----------------------------------------\n";
        cout << "Нажмите Enter, чтобы увидеть ответ...";
        string dummy;
        std::getline(cin, dummy);

        cout << "\nОтвет: " << c.answer << "\n\n";
        if (!c.source.empty())
            cout << "Источник: " << c.source << "\n\n";

        // Пользователь оценивает себя
        int score = ask_int(
            "Оцените ваш ответ (1 — не помню ... 5 — отлично, 0 — прервать сессию): ",
            0, 5);

        if (score == 0) {
            cout << "\nСессия прервана.\n";
            break;
        }

        c.history.push_back(score);
        int days = intervalDaysForScore(score);
        c.next_review = dateAfterDays(days);
        cout << "Оценка " << score << " сохранена. Следующий показ: "
             << c.next_review << " (через " << days << " дн.)\n";
        save_deck(); // сохраняем сразу, чтобы оценка и дата не потерялись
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


        size_t due_count = 0;
        for (const Card& card : Deck) {
            if (is_due_today(card)) ++due_count;
        }
		cout << "Карточек: " << Deck.size()
             << " (к повторению сегодня: " << due_count << ")\n";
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
