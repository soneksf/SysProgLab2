#include <iostream>   // cin, cout, cerr
#include <fstream>    // ifstream
#include <string>     // string
#include <vector>     // vector
#include <regex>      // regex, smatch, regex_search
#include <algorithm>  // find
using namespace std;

struct Token {
    string text;
    string type;
    int line;
    int col;
};

static const vector<string> python_keywords = {
    "False","None","True","and","as","assert","async","await","break","class","continue",
    "def","del","elif","else","except","finally","for","from","global","if","import",
    "in","is","lambda","nonlocal","not","or","pass","raise","return","try","while","with","yield"
};

// ANSI colors (for --color)
string color_for(const string& type) {
    if (type == "KEYWORD") return "\033[1;35m"; // magenta
    if (type == "IDENT") return "\033[0;37m"; // white
    if (type == "INT" || type == "FLOAT" || type == "HEX") return "\033[1;33m"; // yellow
    if (type == "STRING") return "\033[0;32m"; // green
    if (type == "COMMENT") return "\033[0;90m"; // bright black
    if (type == "OP") return "\033[1;34m"; // blue
    if (type == "DELIM") return "\033[1;36m"; // cyan
    if (type == "UNKNOWN") return "\033[1;41m"; // red bg
    return "\033[0m";
}

int main(int argc, char** argv) {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    // Для тестування: використати фіксований файл, якщо аргументи не передані
    string fname = "test.py";
    bool use_color = false;

    if (argc >= 2) {
        fname = argv[1];
        if (argc >= 3 && string(argv[2]) == "--color")
            use_color = true;
    }
    else {
        cout << "No arguments provided. Using default: test.py\n";
        cout << "Normal usage: " << argv[0] << " <file.py> [--color]\n\n";
    }

    // Решта коду без змін...
    ifstream f(fname);
    if (!f) {
        cerr << "Cannot open file: " << fname << "\n";
        cerr << "Make sure test.py exists in the current directory!\n";
        return 2;
    }
    string input((istreambuf_iterator<char>(f)), istreambuf_iterator<char>());

    // Prepare token regexes (ordered by priority; anchored with ^)
    // Each entry: (type, regex)
    vector<pair<string, string>> rules = {
        // Newline (we keep for line counting)
        {"NEWLINE", R"(^\r\n|^\n|^\r)"},
        // Whitespace (skip)
        {"WS", R"(^[ \t\f\v]+)"},
        // Comments: from # to end of line
        {"COMMENT", R"(^\#[^\n\r]*)"},
        // Triple-quoted strings ('''...''' or """..."""), non-greedy with DOTALL behaviour simulated
        // We'll match triple quotes greedily up to next triple quotes or EOF
        {"TRIPLESTRING", R"(^('{3}|"{3})(?:.|\n|\r)*?\1)"},
        // Single/double quoted strings (with escapes)
        {"STRING", R"(^'(?:\\.|[^'\\\n])*'|^\"(?:\\.|[^\"\\\n])*\" )"},
        // Hex numbers: 0x...
        {"HEX", R"(^0[xX][0-9a-fA-F]+)"},
        // Float: digits.digits (with optional exponent), or .digits, or digits.
        {"FLOAT", R"(^([0-9]+(\.[0-9]*)|\.[0-9]+)([eE][+-]?[0-9]+)?)"},
        // Integer (decimal)
        {"INT", R"(^[0-9]+)"},
        // Identifiers (and keywords)
        {"IDENT", R"(^[A-Za-z_][A-Za-z0-9_]*)"},
        // Multi-char operators (longer first)
        {"OP", R"(^\*\*|^//=|^==|^!=|^<=|^>=|^<<|^>>|^\+=|^-=?|^\*=|^/=|^//=|^%=|^\^=|^\|=|^&=)"},
        // Simple single-char operators and delimiters
        {"OP", R"(^[\+\-\*/%&\|\^~<>:=@])"},
        {"DELIM", R"(^[\(\)\[\]\{\},\.:;])"},
        // Any other single printable char (unknown)
        {"UNKNOWN", R"(^.)"}
    };

    // Precompile regexes
    vector<pair<string, regex>> cre;
    cre.reserve(rules.size());
    for (auto& p : rules) {
        cre.emplace_back(p.first, regex(p.second, regex::ECMAScript));
    }

    vector<Token> tokens;
    int pos = 0;
    int line = 1, col = 1;
    int n = (int)input.size();

    while (pos < n) {
        string rem = input.substr(pos);
        bool matched = false;
        // Try each rule in order; take the longest match among those that match (to avoid short-circuit pitfalls)
        int best_len = -1;
        string best_type;
        string best_text;
        for (size_t i = 0; i < cre.size(); ++i) {
            smatch m;
            if (regex_search(rem, m, cre[i].second) && m.position(0) == 0) {
                string s = m.str(0);
                int L = (int)s.size();
                if (L > best_len) {
                    best_len = L;
                    best_type = cre[i].first;
                    best_text = s;
                }
            }
        }
        if (best_len <= 0) {
            // should not happen because UNKNOWN rule matches single char
            cerr << "Lexer internal error at pos " << pos << "\n";
            break;
        }

        // Update position/line/col
        // Special handling: skip WS tokens (don't add to output), treat NEWLINE for line counting
        if (best_type == "WS") {
            for (char c : best_text) {
                if (c == '\n') { line++; col = 1; }
                else col++;
            }
            pos += best_len;
            continue;
        }
        else if (best_type == "NEWLINE") {
            tokens.push_back({ best_text, "NEWLINE", line, col });
            pos += best_len;
            line++;
            col = 1;
            continue;
        }
        else if (best_type == "COMMENT") {
            tokens.push_back({ best_text, "COMMENT", line, col });
            // advance to end of comment (count newlines inside if any, though #... shouldn't contain \n)
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "TRIPLESTRING" || best_type == "STRING") {
            tokens.push_back({ best_text, "STRING", line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "IDENT") {
            // check if keyword
            string t = best_text;
            if (find(python_keywords.begin(), python_keywords.end(), t) != python_keywords.end()) {
                tokens.push_back({ t, "KEYWORD", line, col });
            }
            else {
                tokens.push_back({ t, "IDENT", line, col });
            }
            for (char c : t) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "HEX" || best_type == "FLOAT" || best_type == "INT") {
            string typ = (best_type == "HEX") ? "HEX" : (best_type == "FLOAT") ? "FLOAT" : "INT";
            tokens.push_back({ best_text, typ, line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "OP") {
            tokens.push_back({ best_text, "OP", line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "DELIM") {
            tokens.push_back({ best_text, "DELIM", line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else if (best_type == "UNKNOWN") {
            tokens.push_back({ best_text, "UNKNOWN", line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
        else {
            // fallback
            tokens.push_back({ best_text, best_type, line, col });
            for (char c : best_text) { if (c == '\n') { line++; col = 1; } else col++; }
            pos += best_len;
            continue;
        }
    } // end while

    // Output tokens
    for (auto& tk : tokens) {
        if (use_color) {
            string col = color_for(tk.type);
            cout << col << tk.text << "\033[0m";
            // align: show type after
            cout << "  <" << tk.type << ">\n";
        }
        else {
            // escape newlines for nicer single-line output
            string t = tk.text;
            string esc;
            for (char c : t) {
                if (c == '\n') esc += "\\n";
                else if (c == '\r') esc += "\\r";
                else esc.push_back(c);
            }
            cout << "<" << esc << ", " << tk.type << ">\n";
        }
    }

    return 0;
}