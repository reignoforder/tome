// SPDX-License-Identifier: GPL-3.0-or-later
#include "i18n.h"

#include <atomic>
#include <mutex>

namespace tome::i18n {
namespace {

bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

// The language part of a normalized code: "pt" of "pt-BR".
std::string_view base_of(std::string_view code) {
    return code.substr(0, code.find('-'));
}

// The code's subtags after the language: script (4 letters) and region.
void split_code(std::string_view code, std::string_view& script, std::string_view& region) {
    script = region = {};
    size_t at = code.find('-');
    while (at != std::string_view::npos) {
        size_t next = code.find('-', at + 1);
        std::string_view part = code.substr(at + 1, next == std::string_view::npos ? next : next - at - 1);
        if (part.size() == 4 && script.empty() && region.empty()) script = part;
        else if ((part.size() == 2 || part.size() == 3) && region.empty()) region = part;
        at = next;
    }
}

enum class Rule { OneOther, ZeroOneOther, Slavic, Polish, Czech, Other };

Rule rule_of(std::string_view code) {
    const std::string_view base = base_of(code);
    for (const char* l : {"zh", "ja", "ko", "vi", "th", "id", "ms", "lo", "my", "km"}) {
        if (base == l) return Rule::Other;
    }
    for (const char* l : {"ru", "uk", "be"}) {
        if (base == l) return Rule::Slavic;
    }
    if (base == "pl") return Rule::Polish;
    if (base == "cs" || base == "sk") return Rule::Czech;
    if (base == "fr" || (base == "pt" && code != "pt-PT")) return Rule::ZeroOneOther;
    return Rule::OneOther;
}

bool forms_valid(const std::string& key, const std::vector<std::string>& forms, bool plural, std::string& why) {
    const uint32_t want = placeholders(key);
    for (const std::string& f : forms) {
        const uint32_t got = placeholders(f);
        // A plural form may use the count ({0}) or leave it out ("one key", "a key").
        if (plural ? (got | 1u) != (want | 1u) : got != want) {
            why = "uses other placeholders ({0}, {1}...) than its English text";
            return false;
        }
    }
    return true;
}

std::atomic<const Catalog*> g_current{nullptr};
std::mutex g_keep_lock;
std::vector<std::shared_ptr<const Catalog>>& kept() {
    static std::vector<std::shared_ptr<const Catalog>> v;
    return v;
}

const std::vector<std::string>* lookup(const Catalog* catalog, std::string_view english) {
    if (!catalog) return nullptr;
    auto it = catalog->strings.find(std::string(english));
    return it == catalog->strings.end() ? nullptr : &it->second;
}

} // namespace

std::string normalize_code(std::string_view code) {
    std::string out;
    size_t index = 0;
    size_t start = 0;
    while (start <= code.size()) {
        size_t end = start;
        while (end < code.size() && code[end] != '-' && code[end] != '_') ++end;
        std::string_view part = code.substr(start, end - start);
        if (part.empty() || part.size() > 8) return "";
        for (char c : part) {
            if (!is_alpha(c) && !is_digit(c)) return "";
        }
        std::string p(part);
        if (index == 0) {
            if (part.size() < 2 || part.size() > 3) return "";
            for (char& c : p) {
                if (!is_alpha(c)) return "";
                c = lower(c);
            }
        } else if (part.size() == 4 && is_alpha(part[0])) {
            for (char& c : p) c = lower(c);
            p[0] = upper(p[0]);
        } else if (part.size() == 2) {
            for (char& c : p) c = upper(c);
        } else {
            for (char& c : p) c = lower(c);
        }
        if (index > 0) out += '-';
        out += p;
        ++index;
        if (end == code.size()) break;
        start = end + 1;
    }
    return out;
}

std::vector<std::string> plural_forms(std::string_view code) {
    switch (rule_of(code)) {
    case Rule::Other: return {"other"};
    case Rule::Slavic:
    case Rule::Polish: return {"one", "few", "many"};
    case Rule::Czech: return {"one", "few", "other"};
    case Rule::OneOther:
    case Rule::ZeroOneOther: break;
    }
    return {"one", "other"};
}

size_t plural_index(std::string_view code, uint64_t n) {
    const uint64_t n10 = n % 10, n100 = n % 100;
    const bool few = n10 >= 2 && n10 <= 4 && !(n100 >= 12 && n100 <= 14);
    switch (rule_of(code)) {
    case Rule::Other: return 0;
    case Rule::OneOther: return n == 1 ? 0 : 1;
    case Rule::ZeroOneOther: return n <= 1 ? 0 : 1;
    case Rule::Slavic: return n10 == 1 && n100 != 11 ? 0 : few ? 1 : 2;
    case Rule::Polish: return n == 1 ? 0 : few ? 1 : 2;
    case Rule::Czech: return n == 1 ? 0 : (n >= 2 && n <= 4) ? 1 : 2;
    }
    return 0;
}

bool parse_catalog(const json::Value& root, Catalog& out, std::vector<std::string>& errors,
                   std::vector<std::string>& warnings) {
    out = Catalog{};
    if (!root.is_object()) {
        errors.push_back("a catalog is a JSON object");
        return false;
    }
    const json::Value* language = root.find("language");
    if (!language || !language->is_string() || normalize_code(language->as_string()).empty()) {
        errors.push_back("\"language\" must be a language code such as \"de\" or \"pt-BR\"");
        return false;
    }
    out.language = normalize_code(language->as_string());
    const json::Value* strings = root.find("strings");
    if (!strings || !strings->is_object()) {
        errors.push_back("\"strings\" must be an object");
        return false;
    }
    auto text = [&](const char* key) -> std::string {
        const json::Value* v = root.find(key);
        if (!v) return "";
        if (!v->is_string()) {
            warnings.push_back(std::string("\"") + key + "\" must be a string");
            return "";
        }
        return v->as_string();
    };
    out.name = text("name");
    if (out.name.empty()) out.name = out.language;
    out.english_name = text("english_name");
    if (const json::Value* t = root.find("translators"); t && t->is_array()) {
        for (const json::Value& name : t->items()) {
            if (name.is_string()) out.translators.push_back(name.as_string());
        }
    }
    const size_t form_count = plural_forms(out.language).size();
    for (const auto& [key, value] : strings->members()) {
        std::vector<std::string> forms;
        bool plural = false;
        if (value.is_string()) {
            forms.push_back(value.as_string());
        } else if (value.is_array()) {
            plural = true;
            for (const json::Value& f : value.items()) {
                if (!f.is_string()) {
                    forms.clear();
                    break;
                }
                forms.push_back(f.as_string());
            }
            if (forms.size() != form_count) {
                warnings.push_back("\"" + key + "\": needs " + std::to_string(form_count) +
                                   " plural forms (strings) for " + out.language);
                continue;
            }
        } else {
            warnings.push_back("\"" + key + "\": a translation is a string, or an array of plural forms");
            continue;
        }
        std::string why;
        if (!forms_valid(key, forms, plural, why)) {
            warnings.push_back("\"" + key + "\": " + why);
            continue;
        }
        if (!out.strings.emplace(key, std::move(forms)).second) {
            warnings.push_back("\"" + key + "\": translated twice; the first is used");
        }
    }
    return true;
}

bool parse_catalog_text(std::string_view text, Catalog& out, std::vector<std::string>& errors,
                        std::vector<std::string>& warnings) {
    json::Value root;
    json::ParseResult r = json::parse(text, root);
    if (!r.ok) {
        errors.push_back(r.error);
        return false;
    }
    return parse_catalog(root, out, errors, warnings);
}

std::string choose(std::string_view setting, const std::vector<std::string>& available,
                   const std::vector<std::string>& system) {
    auto has = [&](std::string_view code) {
        for (const std::string& a : available) {
            if (a == code) return true;
        }
        return false;
    };
    const std::string chosen = normalize_code(setting);
    if (!chosen.empty() && (chosen == "en" || has(chosen))) return chosen;
    for (const std::string& raw : system) {
        const std::string code = normalize_code(raw);
        if (code.empty()) continue;
        const std::string base(base_of(code));
        std::vector<std::string> candidates{code};
        if (base == "zh") {
            std::string_view script, region;
            split_code(code, script, region);
            const bool traditional = script == "Hant" ||
                                     (script.empty() && (region == "TW" || region == "HK" || region == "MO"));
            candidates.push_back(traditional ? "zh-TW" : "zh-CN");
        }
        candidates.push_back(base);
        for (const std::string& c : candidates) {
            if (c == "en" || has(c)) return c;
        }
        // Another region of the same language: pt-BR for pt-PT.
        for (const std::string& a : available) {
            if (base_of(a) == base && base != "zh") return a;
        }
    }
    return "en";
}

void set_current(std::shared_ptr<const Catalog> catalog) {
    const Catalog* raw = catalog.get();
    if (catalog) {
        std::lock_guard<std::mutex> hold(g_keep_lock);
        kept().push_back(std::move(catalog));
    }
    g_current.store(raw, std::memory_order_release);
}

const Catalog* current() {
    return g_current.load(std::memory_order_acquire);
}

uint32_t placeholders(std::string_view text) {
    uint32_t bits = 0;
    for (size_t i = 0; i + 2 < text.size(); ++i) {
        if (text[i] == '{' && is_digit(text[i + 1]) && text[i + 2] == '}') bits |= 1u << (text[i + 1] - '0');
    }
    return bits;
}

std::string format(std::string_view pattern, std::initializer_list<std::string_view> args) {
    std::string out;
    out.reserve(pattern.size());
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && is_digit(pattern[i + 1]) && pattern[i + 2] == '}') {
            const size_t index = static_cast<size_t>(pattern[i + 1] - '0');
            if (index < args.size()) {
                out += *(args.begin() + index);
                i += 2;
                continue;
            }
        }
        out += pattern[i];
    }
    return out;
}

std::string format(std::string_view pattern, const std::vector<std::string>& args) {
    std::string out;
    out.reserve(pattern.size());
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && is_digit(pattern[i + 1]) && pattern[i + 2] == '}') {
            const size_t index = static_cast<size_t>(pattern[i + 1] - '0');
            if (index < args.size()) {
                out += args[index];
                i += 2;
                continue;
            }
        }
        out += pattern[i];
    }
    return out;
}

std::string tr(const Catalog* catalog, std::string_view english) {
    const std::vector<std::string>* forms = lookup(catalog, english);
    return forms && forms->size() == 1 ? (*forms)[0] : std::string(english);
}

std::string tr_n(const Catalog* catalog, std::string_view one, std::string_view other, uint64_t n,
                 std::initializer_list<std::string_view> args) {
    const std::string count = std::to_string(n);
    std::vector<std::string> all{count};
    for (std::string_view a : args) all.emplace_back(a);
    const std::vector<std::string>* forms = lookup(catalog, other);
    if (forms && !forms->empty()) {
        const size_t index = plural_index(catalog->language, n);
        return format((*forms)[index < forms->size() ? index : forms->size() - 1], all);
    }
    return format(n == 1 ? one : other, all);
}

std::string tr(std::string_view english) {
    return tr(current(), english);
}

std::string tr(std::string_view english, std::initializer_list<std::string_view> args) {
    return format(tr(current(), english), args);
}

std::string tr_n(std::string_view one, std::string_view other, uint64_t n,
                 std::initializer_list<std::string_view> args) {
    return tr_n(current(), one, other, n, args);
}

} // namespace tome::i18n
