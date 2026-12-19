Флеш-карточки. Описание находится в docs/PROPOSAL.md
В проекте уже по умолчанию вбит текст про российский парламент, и сгенерированно 5 карточек на эту тему.
В папке Texts находится этот текст и текст про октябрьскую революцию, можно тестировать на них, или добавить в эту же папку свой текст

Запуск сервера:
cd PRAC/llama.cpp
./build/bin/llama-server -m /home/Wonder_f/PRAC/llama.cpp/models/Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M.gguf -c 2048 -t 4 --port 9931

Сборка:
cmake -S . -B build && cmake --build build

Запуск:
cd build && ./app