#ifndef EMOJISEARCH_H
#define EMOJISEARCH_H

#include "stickers/emojiNames.h"

#include <cctype>
#include <string>
#include <vector>

namespace EmojiSearch {

// Whether a word of `text` (split at spaces and underscores) starts with `word`.
inline bool hasWord(const char *text, const std::string &word)
{
    for (const char *p = text; *p;) {
        if (std::string(p).compare(0, word.size(), word) == 0)
            return true;
        while (*p && *p != ' ' && *p != '_')
            ++p;
        while (*p == ' ' || *p == '_')
            ++p;
    }
    return false;
}

// 2 when one of the shortcodes is `code`, 1 when one starts with it, else 0.
inline int codeMatch(const char *codes, const std::string &code)
{
    int best = 0;
    for (const char *p = codes; *p;) {
        const char *end = p;
        while (*end && *end != ' ')
            ++end;
        const std::string one(p, end);
        if (one == code)
            return 2;
        if (one.compare(0, code.size(), code) == 0)
            best = 1;
        p = *end ? end + 1 : end;
    }
    return best;
}

// The rows of kEmojiNames for what was typed ("heart", "red hea", "thumbs_up", any case), at most `limit`: the shortcode itself, those
// that start with it, then those whose shortcodes and name hold each word (as a word's start), then with the other words too. Each
// in the picker's order.
inline std::vector<int> find(const std::string &typed, int limit)
{
    std::vector<std::string> words;
    std::string code;
    for (std::string::size_type i = 0; i <= typed.size(); ++i) {
        const char c = i < typed.size() ? char(std::tolower((unsigned char)typed[i])) : ' ';
        if (c == ' ' || c == '_') {
            if (words.empty() || !words.back().empty())
                words.push_back(std::string());
        } else {
            if (words.empty())
                words.push_back(std::string());
            words.back() += c;
        }
    }
    while (!words.empty() && words.back().empty())
        words.pop_back();
    if (!words.empty() && words.front().empty())
        words.erase(words.begin());
    std::vector<int> found;
    if (words.empty())
        return found;
    for (std::string::size_type i = 0; i < words.size(); ++i)
        code += (i ? "_" : "") + words[i];
    std::vector<int> ranks[4];
    const int count = sizeof kEmojiNames / sizeof *kEmojiNames;
    for (int i = 0; i < count; ++i) {
        const EmojiName &e = kEmojiNames[i];
        const int match = codeMatch(e.codes, code);
        int rank = match == 2 ? 0 : match == 1 ? 1 : 2;
        for (std::string::size_type w = 0; w < words.size() && rank >= 2 && rank < 4; ++w) {
            if (hasWord(e.codes, words[w]) || hasWord(e.name, words[w]))
                continue;
            rank = hasWord(e.words, words[w]) ? 3 : 4;
        }
        if (rank < 4)
            ranks[rank].push_back(i);
    }
    for (int r = 0; r < 4; ++r) {
        for (std::string::size_type i = 0; i < ranks[r].size() && int(found.size()) < limit; ++i)
            found.push_back(ranks[r][i]);
    }
    return found;
}

// The emoji of a whole shortcode, without its colons; "" for none.
inline const char *byCode(std::string code)
{
    for (std::string::size_type i = 0; i < code.size(); ++i)
        code[i] = char(std::tolower((unsigned char)code[i]));
    for (unsigned i = 0; i < sizeof kEmojiNames / sizeof *kEmojiNames; ++i) {
        if (codeMatch(kEmojiNames[i].codes, code) == 2)
            return kEmojiNames[i].emoji;
    }
    return "";
}

}

#endif
