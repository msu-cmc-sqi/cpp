#include "ReportBuilder.hpp"
#include <iomanip>
#include <sstream>

std::string ReportBuilder::buildMarkdown(
    const std::string& input_filename,
    const std::vector<std::string>& raw_lines,
    const std::vector<ErrorGroup>& groups,
    const AnalysisResult& analysis
) {
    std::ostringstream md;
    md << "# Отчёт диагностики сбоя (Чёрный ящик)\n\n";
    md << "- **Исходный файл:** `" << input_filename << "` (всего строк: " << raw_lines.size() << ")\n";
    md << "- **Уникальных групп сбоев:** " << groups.size() << "\n";
    md << "- **Время анализа моделью:** " << std::fixed << std::setprecision(1) << analysis.elapsed_ms << " мс\n\n";

    md << "## 1. Заключение\n\n";
    if (!analysis.success) {
        md << "> **Ошибка анализа модели:** " << analysis.error_message << "\n>\n"
           << "> Ниже приведена детерминированная сводка, собранная C++-парсером.\n\n";
    } else {
        std::string badge = "Недостаточно данных";
        if (analysis.confidence == "confirmed_fact") badge = "Подтверждённый факт";
        else if (analysis.confidence == "hypothesis") badge = "Гипотеза";

        md << "- **Статус вывода:** **" << badge << "**\n";
        md << "- **Что сломалось:** " << analysis.what_broke << "\n";
        md << "- **Что проверить первым:** " << analysis.first_check << "\n\n";

        if (!analysis.evidence_lines.empty()) {
            md << "### Подтверждающие строки из лога\n";
            for (int ln : analysis.evidence_lines) {
                md << "- `" << input_filename << ":" << ln << "` → `" << raw_lines[ln - 1] << "`\n";
            }
            md << "\n";
        }
    }

    md << "## 2. Хронология и группировка событий\n\n";
    if (groups.empty()) {
        md << "Предупреждения и ошибки в заданном диапазоне не найдены.\n";
    } else {
        for (const auto& g : groups) {
            md << "### [" << g.level << "] [" << g.component << "] — повторов: " << g.count << "\n";
            md << "- **Первое появление:** `" << input_filename << ":" << g.first_line << "` (" << g.first_timestamp << ")\n";
            md << "- **Последнее появление:** " << g.last_timestamp << "\n";
            md << "- **Сообщение:** `" << g.message << "`\n\n";
        }
    }
    return md.str();
}



