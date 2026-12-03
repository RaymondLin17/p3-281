// PROJECT IDENTIFIER: 01BD41C3BF016AD7E8B6F837DF18926EC3261350
#include <getopt.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std;

struct LogManager {
    struct Entry {
        string timestampStr;
        string category;
        string message;
        size_t sortID = 0;
    };

    struct SortKey {
        long long timestamp;
        size_t categoryID;
        size_t entryID;

        bool operator<(const SortKey &other) const {
            return tie(timestamp, categoryID, entryID) < tie(other.timestamp, other.categoryID, other.entryID);
        }
    };

    vector<Entry> entries; // index = entryID
    vector<SortKey> sortedEntries; // index = sortID

    unordered_map<string, size_t> categoryToID; // lowercase category
    vector<vector<size_t>> categoryIDToEntryIDs; // index = categoryID, entryIDs are sorted

    unordered_map<string, size_t> keywordToID; // lowercase keyword
    vector<vector<size_t>> keywordIDToEntryIDs; // index = keywordID

    deque<size_t> excerptList; // stores entry IDs
    bool didSearch = false;
    vector<size_t> searchResults; // stores sorted entry IDs

    void parseLogFile(const string &filename) {
        ifstream file(filename);
        if (file.fail()) {
            cerr << "Could not open master log file\n";
            exit(1);
        }

        // parse each entry
        Entry parsedEntry;
        set<string> categories; // unique, lowercase, alphabetical
        while (getline(file, parsedEntry.timestampStr, '|') &&
               getline(file, parsedEntry.category, '|') &&
               getline(file, parsedEntry.message)) {
            categories.emplace(toLower(parsedEntry.category));
            entries.push_back(std::move(parsedEntry));
        }

        // assign category IDs
        categoryToID.reserve(categories.size());
        size_t nextCategoryID = 0;
        for (const auto &category : categories) {
            categoryToID[category] = nextCategoryID;
            ++nextCategoryID;
        }
        
        // create sort keys
        sortedEntries.reserve(entries.size());
        for (size_t entryID = 0; entryID < entries.size(); ++entryID) {
            auto &entry = entries[entryID];
            long long timestamp = parseTimestamp(entry.timestampStr);
            size_t categoryID = categoryToID[toLower(entry.category)];

            SortKey sortKey{timestamp, categoryID, entryID};
            sortedEntries.push_back(std::move(sortKey));
        }

        // populate sort ID for each entry
        // store entry IDs per category ID
        // assign keyword IDs and store entry IDs per keyword ID
        sort(sortedEntries.begin(), sortedEntries.end());
        categoryIDToEntryIDs.resize(categories.size());
        for (size_t sortID = 0; sortID < sortedEntries.size(); ++sortID) {
            const auto &sortedEntry = sortedEntries[sortID];

            size_t entryID = sortedEntry.entryID;
            auto &entry = entries[entryID];
            entry.sortID = sortID;

            categoryIDToEntryIDs[sortedEntry.categoryID].emplace_back(entryID);

            addKeywords(entryID, entry.category);
            addKeywords(entryID, entry.message);
        }

        cout << entries.size() << " entries read\n";
    }

    long long parseTimestamp(const string &timestampStr) {
        long long result = 0;
        for (char c : timestampStr) {
            if (c == ':') {
                continue;
            }

            result = result * 10 + (c - '0');
        }

        return result;
    }

    string toLower(string s) {
        transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(tolower(c));
        });

        return s;
    }

    // split by non-alphanumeric character
    vector<string> getKeywords(const string &s) {
        vector<string> keywords;
        string keyword;
        for (char c : toLower(s)) {
            if (isalnum(static_cast<unsigned char>(c))) {
                keyword.push_back(c);
            } else if (!keyword.empty()) {
                keywords.push_back(std::move(keyword));
                keyword.clear();
            }
        }

        // one-off correction
        if (!keyword.empty()) {
            keywords.push_back(std::move(keyword));
        }

        return keywords;
    }

    void addKeywords(size_t entryID, const string &s) {
        auto keywords = getKeywords(s);
        for (auto &keyword : keywords) {
            auto [it, inserted] = keywordToID.try_emplace(std::move(keyword), keywordToID.size());
            if (inserted) {
                keywordIDToEntryIDs.emplace_back();
            }

            auto &entryIDs = keywordIDToEntryIDs[it->second];
            if (entryIDs.empty() || entryIDs.back() != entryID) {
                entryIDs.push_back(entryID);
            }
        }
    }

    void run() {
        char command;
        string junk;

        do {
            cout << "% ";
            cin >> command;

            if (cin.fail()) {
                cerr << "cin entered fail state: exiting" << endl;
                exit(1);
            }

            switch (command) {
            case 't':
                timestampsSearch();
                break;
            case 'm':
                matchingSearch();
                break;
            case 'c':
                categorySearch();
                break;
            case 'k':
                keywordSearch();
                break;
            case 'a':
                appendEntry();
                break;
            case 'r':
                appendSearchResults();
                break;
            case 'd':
                deleteExcerpt();
                break;
            case 'b':
                moveToBegin();
                break;
            case 'e':
                moveToEnd();
                break;
            case 's':
                sortExcerptList();
                break;
            case 'l':
                clearExcerptList();
                break;
            case 'g':
                printSearchResults();
                break;
            case 'p':
                printExcerptList();
                break;
            case 'q':
                break;
            case '#':
                getline(cin, junk);
                break;
            default:
                cerr << "Invalid command: " << command << "\n";
                getline(cin, junk);
                break;
            }
        } while (command != 'q');
    }

    //lower_bound gives you first element >= target
    void timestampsSearch() {
        string startTimestampStr;
        string endTimestampStr;
        cin >> ws; // remove leading whitespace
        getline(cin, startTimestampStr, '|');
        getline(cin, endTimestampStr);

        if (startTimestampStr.size() != 14 || endTimestampStr.size() != 14) {
            cerr << "Timestamps must be exactly 14 characters\n";
            return;
        }

        didSearch = true;
        searchResults.clear();

        long long startTimestamp = parseTimestamp(startTimestampStr);
        long long endTimestamp = parseTimestamp(endTimestampStr);

        // >= startTimestamp AND < endTimestamp + 1
        auto lo = lower_bound(sortedEntries.begin(), sortedEntries.end(), SortKey{startTimestamp, 0, 0});
        auto hi = lower_bound(sortedEntries.begin(), sortedEntries.end(), SortKey{endTimestamp + 1, 0, 0});
        for (auto it = lo; it != hi; ++it) {
            searchResults.push_back(it->entryID);
        }

        cout << "Timestamps search: " << searchResults.size() << " entries found\n";
    }

    void matchingSearch() {
        string timestampStr;
        cin >> ws; // remove leading whitespace
        getline(cin, timestampStr);

        if (timestampStr.size() != 14) {
            cerr << "Timestamps must be exactly 14 characters\n";
            return;
        }

        didSearch = true;
        searchResults.clear();

        long long timestamp = parseTimestamp(timestampStr);

        // >= timestamp AND < timestamp + 1
        auto lo = lower_bound(sortedEntries.begin(), sortedEntries.end(), SortKey{timestamp, 0, 0});
        auto hi = lower_bound(sortedEntries.begin(), sortedEntries.end(), SortKey{timestamp + 1, 0, 0});
        for (auto it = lo; it != hi; ++it) {
            searchResults.push_back(it->entryID);
        }

        cout << "Timestamp search: " << searchResults.size() << " entries found\n";
    }

    void categorySearch() {
        string category;
        cin >> ws; // remove leading whitespace
        getline(cin, category);

        didSearch = true;
        searchResults.clear();

        auto it = categoryToID.find(toLower(category));
        if (it != categoryToID.end()) {
            searchResults = categoryIDToEntryIDs[it->second];
        }

        cout << "Category search: " << searchResults.size() << " entries found\n";
    }

    void keywordSearch() {
        string s;
        cin >> ws; // remove leading whitespace
        getline(cin, s);

        didSearch = true;
        searchResults.clear();

        auto keywords = getKeywords(s);
        for (size_t i = 0; i < keywords.size(); ++i) {
            auto it = keywordToID.find(keywords[i]);
            if (it == keywordToID.end()) {
                searchResults.clear();
                break;
            }
            
            const auto &entryIDs = keywordIDToEntryIDs[it->second];
            if (i == 0) {
                searchResults = entryIDs;
                continue;
            }

            vector<size_t> intersection;
            set_intersection(searchResults.begin(), searchResults.end(),
                             entryIDs.begin(), entryIDs.end(),
                             back_inserter(intersection),
                            [this](size_t lhs, size_t rhs) {
                                return entries[lhs].sortID < entries[rhs].sortID;
                            });

            searchResults = std::move(intersection);
        }

        cout << "Keyword search: " << searchResults.size() << " entries found\n";
    }

    void appendSearchResults() {
        if (!didSearch) {
            cerr << "No previous search\n";
            return;
        }
        
        excerptList.insert(excerptList.end(), searchResults.begin(), searchResults.end());
        
        cout << searchResults.size() << " log entries appended\n";
    }

    void printSearchResults() {
        if (!didSearch) {
            cerr << "No previous search\n";
            return;
        }

        for (size_t entryID : searchResults) {
            printEntry(entryID);
        }
    }

    void appendEntry() {
        size_t entryID;
        cin >> entryID;

        if (entryID >= entries.size()) {
            cerr << "Invalid entry ID: " << entryID << "\n";
            return;
        }

        excerptList.push_back(entryID);
        cout << "log entry " << entryID << " appended\n";
    }

    // returns entryID if delete suceeded
    optional<size_t> deleteExcerpt(size_t excerptID) {
        if (excerptID >= excerptList.size()) {
            cerr << "Invalid excerpt ID: " << excerptID << "\n";
            return std::nullopt;
        }

        size_t entryID = excerptList[excerptID];
        excerptList.erase(excerptList.begin() + static_cast<ptrdiff_t>(excerptID));
        return entryID;
    }

    void deleteExcerpt() {
        size_t excerptID;
        cin >> excerptID;

        auto maybeEntryID = deleteExcerpt(excerptID);
        if (maybeEntryID.has_value()) {
            cout << "Deleted excerpt list entry " << excerptID << "\n";
        }
    }

    void moveToBegin() {
        size_t excerptID;
        cin >> excerptID;

        auto maybeEntryID = deleteExcerpt(excerptID);
        if (maybeEntryID.has_value()) {
            excerptList.push_front(*maybeEntryID);
            cout << "Moved excerpt list entry " << excerptID << "\n";
        }
    }

    void moveToEnd() {
        size_t excerptID;
        cin >> excerptID;

        auto maybeEntryID = deleteExcerpt(excerptID);
        if (maybeEntryID.has_value()) {
            excerptList.push_back(*maybeEntryID);
            cout << "Moved excerpt list entry " << excerptID << "\n";
        }
    }

    void sortExcerptList() {
         cout << "excerpt list sorted\n";
        if (excerptList.empty()) {
            cout << "(previously empty)\n";
        } else {
            cout << "previous ordering:\n";
            printExcerptSummary();
            
            sort(excerptList.begin(), excerptList.end(), [this](size_t lhs, size_t rhs) {
                return entries[lhs].sortID < entries[rhs].sortID;
            });

            cout << "new ordering:\n";
            printExcerptSummary();
        }
    }

    void clearExcerptList() {
        cout << "excerpt list cleared\n";
        if (excerptList.empty()) {
            cout << "(previously empty)\n";
        } else {
            cout << "previous contents:\n";
            printExcerptSummary();
            excerptList.clear();
        }
    }
     
    void printEntry(size_t entryID) {
        const auto &entry = entries[entryID];
        cout << entryID << "|" << entry.timestampStr << "|" << entry.category << "|" << entry.message << "\n";
    }

    void printExcerptEntry(size_t excerptID) {
        cout << excerptID << "|";
        size_t entryID = excerptList[excerptID];
        printEntry(entryID);
    }

    void printExcerptSummary() {
        printExcerptEntry(0);
        cout << "...\n";
        printExcerptEntry(excerptList.size() - 1);
    }

    void printExcerptList() {
        for (size_t excerptID = 0; excerptID < excerptList.size(); ++excerptID) {
            printExcerptEntry(excerptID);
        }
    }
};

void printHelp(const char *prog) {
    cout << "Usage: " << prog << " [-h | --help] [-f | --file] <logfile>\n";
}

string getOptions(int argc, char **argv) {
    static option longOpts[] = {
        {"help", no_argument, nullptr, 'h'},
        {"file", required_argument, nullptr, 'f'},
        {nullptr, 0, nullptr, 0}
    };

    string filename;
    int choice = 0;
    while ((choice = getopt_long(argc, argv, "hf:", longOpts, nullptr)) != -1) {
        switch (choice) {
        case 'h':
            printHelp(argv[0]);
            exit(0);
        case 'f':
            filename = optarg;
            break;
        default:
            cerr << "Unknown option\n";
            exit(1);
        }
    }

    if (filename.empty()) {
        cerr << "No master log file provided\n";
        exit(1);
    }

    return filename;
}

int main(int argc, char** argv) {
    ios_base::sync_with_stdio(false);

    string filename = getOptions(argc, argv);

    LogManager logManager;
    logManager.parseLogFile(filename);
    logManager.run();

    return 0;
}