# Фактические контрольные примеры

| № | Вопрос | Ожидается | Фактически | Итог | мс |
|---|---|---|---|---|---|
| 01 | Как запустить тесты? | answered | answered | PASS | 2638 |
| 02 | Какой стандарт C++ используется? | answered | answered | PASS | 3277 |
| 03 | Как очистить историю? | answered | answered | PASS | 2177 |
| 04 | Как завершить программу? | answered | answered | PASS | 2319 |
| 05 | Where are backups stored? | answered | answered | PASS | 2311 |
| 06 | What is the backup retention? | answered | answered | PASS | 1125 |
| 07 | What are the support hours? | answered | answered | PASS | 1524 |
| 08 | What is the support email? | answered | answered | PASS | 1131 |
| 09 | Локальный сервер модели использует какой порт? | answered | answered | PASS | 1739 |
| 10 | What are the backup retention and the support hours? | answered | answered | PASS | 2854 |
| 11 | What is the tuition price? | not_found | not_found | PASS | 26 |
| 12 | What is the administrator password? | not_found | not_found | PASS | 24 |
| 13 | Как прогнать проверки? | answered | not_found | FAIL | 25 |
| 14 | How many hours is support open per day? | answered | answered | FAIL | 1320 |
| 15 | What are the support prices? | not_found | answered | FAIL | 1714 |

Основные: 12/13. Recall@k: 1.000.

13–14 — отдельные трудные случаи, в основной метрике не учитываются. Критерии, цитаты, stderr, usage и память для каждого случая — в evaluation.json.
