# Фактические контрольные примеры

| № | Вопрос | Ожидается | Фактически | Итог | мс |
|---|---|---|---|---|---|
| 01 | Как запустить тесты? | answered | answered | PASS | 1109 |
| 02 | Какой стандарт C++ используется? | answered | answered | PASS | 3000 |
| 03 | Как очистить историю? | answered | answered | PASS | 2463 |
| 04 | Как завершить программу? | answered | answered | PASS | 2328 |
| 05 | Where are backups stored? | answered | answered | PASS | 2623 |
| 06 | What is the backup retention? | answered | answered | PASS | 1027 |
| 07 | What are the support hours? | answered | answered | PASS | 1335 |
| 08 | What is the support email? | answered | answered | PASS | 1154 |
| 09 | Локальный сервер модели использует какой порт? | answered | answered | PASS | 1442 |
| 10 | What are the backup retention and the support hours? | answered | answered | PASS | 2156 |
| 11 | What is the tuition price? | not_found | not_found | PASS | 24 |
| 12 | What is the administrator password? | not_found | not_found | PASS | 24 |
| 13 | Как прогнать проверки? | answered | not_found | FAIL | 21 |
| 14 | How many hours is support open per day? | answered | answered | FAIL | 1240 |
| 15 | What are the support prices? | not_found | answered | FAIL | 1472 |

Основные: 12/13. Recall@k: 1.000.

13–14 — отдельные трудные случаи, в основной метрике не учитываются. Критерии, цитаты, stderr, usage и память для каждого случая — в evaluation.json.
