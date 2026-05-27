#pragma once

#include <algorithm>
#include <sstream>
#include <fstream>
#include <iostream>
#include <vector>

enum FileType { VIDEO, AUDIO, UNKNOWN };

const std::string library_path = "/home/aadith/Documents/CPP/Networking/db/library.db";

struct Files {
  FileType type = UNKNOWN;
  long long filesize = 0;
  std::string full_path;

  std::string get_name() const {
    size_t last_slash = full_path.find_last_of("/\\");
    return (last_slash == std::string::npos) ? full_path
                                             : full_path.substr(last_slash + 1);
  }

  int relevance = 0;
};

struct FileInfo {
  long long filesize;
  char extension[10];
  char title[110];
};

struct Library {
  std::vector<Files> files;

  std::string db_path = library_path;

  void sortByRelevance() {
    std::sort(files.begin(), files.end(), [](const Files &a, const Files &b) {
      return a.relevance > b.relevance;
    });
  }

  Files *findFile(const std::string &query) {
    std::string lower_query = query;
    std::transform(lower_query.begin(), lower_query.end(), lower_query.begin(),
                   ::tolower);

    std::istringstream iss(lower_query);
    std::vector<std::string> words;
    std::string word;
    while (iss >> word) {
      words.push_back(word);
    }
    for (auto &f : files) {
      std::string lower_path = f.full_path;
      std::transform(lower_path.begin(), lower_path.end(), lower_path.begin(),
                     ::tolower);

      bool matches_all_words = true;

      for (const auto &w : words) {
        if (lower_path.find(w) == std::string::npos) {
          matches_all_words = false;
          break;
        }
      }
      if (matches_all_words) {
        return &f;
      }
    }
    return nullptr;
  }
  void addFile(const Files &file) {
    files.push_back(file);
    for (const auto &item : files) {
      std::cout << "File: " << item.get_name()
                << "Relevance: " << item.relevance << '\n';
    }
  }
  void loadFromFile() {
    std::ifstream in(db_path, std::ios::binary);
    if (!in.is_open()) {
      std::cout << "No existing library database found. Starting fresh.\n";
      return;
    }

    files.clear();
    while (in.peek() != EOF) {
      Files f;
      size_t path_len;
      if (!in.read(reinterpret_cast<char *>(&path_len), sizeof(path_len)))
        break;

      f.full_path.resize(path_len);
      in.read(&f.full_path[0], path_len);

      in.read(reinterpret_cast<char *>(&f.type), sizeof(f.type));
      in.read(reinterpret_cast<char *>(&f.filesize), sizeof(f.filesize));
      in.read(reinterpret_cast<char *>(&f.relevance), sizeof(f.relevance));

      files.push_back(f);
    }
    in.close();
    std::cout << "Loaded " << files.size() << " cached files from " << db_path
              << ".\n";
  }

  void saveToFile() const {
    std::ofstream out(db_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      std::cerr << "Failed to open database for saving!\n";
      return;
    }
    for (const auto &f : files) {
      size_t path_len = f.full_path.size();
      out.write(reinterpret_cast<const char *>(&path_len), sizeof(path_len));
      out.write(f.full_path.c_str(), path_len);
      out.write(reinterpret_cast<const char *>(&f.type), sizeof(f.type));
      out.write(reinterpret_cast<const char *>(&f.filesize),
                sizeof(f.filesize));
      out.write(reinterpret_cast<const char *>(&f.relevance),
                sizeof(f.relevance));
    }
    out.close();
  }
};