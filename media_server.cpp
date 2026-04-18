
#include "YTDownloader.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <mutex>
#include <netinet/in.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

enum FileType { VIDEO, AUDIO, UNKNOWN };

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

struct Library {
  std::vector<Files> files;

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
    for (auto item : files) {
      std::cout << "File: " << item.get_name() << "Relevance: " << item.relevance << '\n';
    }
  }
  void loadFromFile(const std::string &db_path) {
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

  void saveToFile(const std::string &db_path) const {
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

struct FileInfo {
  long long filesize;
  char extension[10];
  char title[110];
};

class MediaServer {
public:
  int server_fd;
  Library media_library;
  YoutubeDownloader yt_dl;
  std::mutex ram_mutex;

  std::atomic<bool> is_running;
  std::thread maintenance_thread;

  MediaServer() {
    server_fd = -1;
    is_running = true;
    media_library.loadFromFile("library.db");

    maintenance_thread = std::thread(&MediaServer::maintenanceWorker, this);
  }

  ~MediaServer() {
    std::cout << "\nSaving library to disk before exit...\n";
    is_running = false;
    if (maintenance_thread.joinable()) {
      maintenance_thread.join();
    }

    media_library.saveToFile("library.db");
  }
  int initializeServer() {
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
      std::cout << "Socket creation failed!\n";
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(8080);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
      std::cout << "Binding failed\n";
      return -1;
    }

    if (listen(server_fd, 5) == -1) {
      std::cout << "Listening failed\n";
    }
    return 0;
  }
  void maintenanceWorker() {
    while (is_running) {
      for (int i = 0; i < 300 && is_running; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
      }

      if (!is_running)
        break;

      {
        std::lock_guard<std::mutex> lock(ram_mutex);
        // media_library.saveToFile("library.db");
        media_library.sortByRelevance();
      }
    }
  }
  void runServer() {
    std::cout << "Server running on port 8080...\n";
    struct sockaddr_in client_address = {0};
    socklen_t addrlen = sizeof(client_address);

    // 1. Change 'true' to 'is_running'
    while (is_running) {
      int new_socket =
          accept(server_fd, (struct sockaddr *)&client_address, &addrlen);

      if (new_socket >= 0) {
        std::thread t(&MediaServer::handle_client, this, new_socket);
        t.detach();
      } else {
        // 2. If accept fails AND we are shutting down, break the loop!
        if (!is_running) {
          break;
        }
      }
    }

    if (server_fd != -1) {
      close(server_fd);
    }
  }

private:
  Files handleQuery(std::string query) {
    {
      std::lock_guard<std::mutex> lock(ram_mutex);
      if (Files *match = media_library.findFile(query)) {
        match->relevance++;
        Files safe_copy = *match;
        // media_library.sortByRelevance();
        return safe_copy;
      }
    }

    Files new_file{};
    new_file.full_path = yt_dl.runProgram(query);

    if (!new_file.full_path.empty()) {
      std::lock_guard<std::mutex> lock(ram_mutex);

      new_file.type = AUDIO;
      new_file.relevance = 1;

      media_library.addFile(new_file);
      // media_library.sortByRelevance();

      return new_file;
    }
    return Files();
  }
  void handle_client(int socket) {
    while (true) {
      const char *requestSearchQuery = "Enter the query to search and download: ";
      send(socket, requestSearchQuery, strlen(requestSearchQuery), 0);

      char buffer[1024] = {0};
      int valread = read(socket, buffer, 1024);

      if (valread == 0) {
        std::cout << "Client finished and closed connection normally.\n";
        break;
      } else if (valread < 0) {
        if (errno == ECONNRESET) {
          std::cout << "Client exited after download.\n";
        } else {
          std::cout << "Read error occurred: " << strerror(errno) << "\n";
        }
        break;
      }

      std::string searchQuery(buffer);
      searchQuery.erase(
          std::remove(searchQuery.begin(), searchQuery.end(), '\n'),
          searchQuery.cend());
      searchQuery.erase(
          std::remove(searchQuery.begin(), searchQuery.end(), '\r'),
          searchQuery.cend());

      Files file = handleQuery(searchQuery);

      if (file.type != UNKNOWN) {
        send_file(socket, file.full_path);
      } else {
        FileInfo error_info = {0};
        error_info.filesize = -1;
        send(socket, &error_info, sizeof(error_info), 0);
      }
    }
    close(socket);
  }
  void send_file(int socket, std::string filename) {
    FileInfo info = {0};
    memset(&info, 0, sizeof(info));

    struct stat st;
    if (stat(filename.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
      std::cout << "Error: " << filename << " is not a valid file.\n";
      info.filesize = -1;
      send(socket, &info, sizeof(info), 0);
      return;
    }

    int file_fd = open(filename.c_str(), O_RDONLY);
    if (file_fd < 0) {
      info.filesize = -1;
      send(socket, &info, sizeof(info), 0);
      return;
    }

    info.filesize = st.st_size;

    size_t last_slash = filename.find_last_of("/\\");
    std::string base_name = (last_slash == std::string::npos)
                                ? filename
                                : filename.substr(last_slash + 1);

    size_t dot_pos = base_name.find_last_of(".");
    if (dot_pos != std::string::npos) {
      std::string title = base_name.substr(0, dot_pos);
      std::string ext = base_name.substr(dot_pos);
      strncpy(info.title, title.c_str(), sizeof(info.title) - 1);
      strncpy(info.extension, ext.c_str(), sizeof(info.extension) - 1);
    }

    send(socket, &info, sizeof(info), 0);

    std::cout << "Sending: " << filename << " ("
              << (info.filesize / (1024.0 * 1024 * 1024)) << " GB)\n";

    off_t offset = 0;
    long long last_offset = 0;
    auto last_update_time = std::chrono::steady_clock::now();

    while (offset < info.filesize) {
      ssize_t sent = sendfile(socket, file_fd, &offset, info.filesize - offset);
      if (sent <= 0)
        break;

      auto current_time = std::chrono::steady_clock::now();
      std::chrono::duration<double> elapsed = current_time - last_update_time;

      if (elapsed.count() >= 1.0) {
        double speed =
            (offset - last_offset) / (1024.0 * 1024.0) / elapsed.count();
        std::printf("\rUploading: %.2f%% | Speed: %.2f MB/s   ",
                    (offset * 100.0f / info.filesize), speed);
        std::fflush(stdout);

        last_update_time = current_time;
        last_offset = offset;
      }
    }
    std::cout << "\nDone sending file.\n";
    close(file_fd);
  }
};

MediaServer *global_server = nullptr;

void handle_sigint(int sig) {
  std::cout << "\nCaught signal " << sig << " (Ctrl+C). Shutting down...\n";
  if (global_server) {
    global_server->is_running = false; // 1. Tell all loops to stop!

    if (global_server->server_fd != -1) {
      // 2. Safely unblock the accept() call
      shutdown(global_server->server_fd, SHUT_RDWR);
      close(global_server->server_fd);
      global_server->server_fd = -1; // Prevent double-closing
    }
  }
}

int main() {
  MediaServer server;
  global_server = &server;

  signal(SIGINT, handle_sigint);

  if (server.initializeServer() == 0) {
    server.runServer();
  }
  return 0;
}