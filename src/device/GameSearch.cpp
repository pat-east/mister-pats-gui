#include "GameSearch.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

bool GameSearch::matches(const std::string &title, const std::string &system,
                         const std::string &query, bool includeSystem) {
    std::istringstream input(query);
    std::vector<std::string> terms;
    for (std::string term; input >> term;) {
        std::transform(term.begin(), term.end(), term.begin(), [](unsigned char ch) {
            return char(std::tolower(ch));
        });
        terms.push_back(std::move(term));
    }
    if (terms.empty()) return false;

    std::vector<std::string> words;
    auto collectWords = [&words](const std::string &text) {
        std::string word;
        for (unsigned char ch : text) {
            if (ch >= 0x80 || std::isalnum(ch)) word.push_back(char(std::tolower(ch)));
            else if (!word.empty()) { words.push_back(std::move(word)); word.clear(); }
        }
        if (!word.empty()) words.push_back(std::move(word));
    };
    collectWords(title);
    if (includeSystem) collectWords(system);

    for (const std::string &term : terms) {
        bool found = false;
        for (const std::string &word : words) {
            if (word.compare(0, term.size(), term) == 0) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}
