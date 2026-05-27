
#include "YTDownloader.h"
#include "library.h"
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

    while (is_running) {
      int new_socket =
          accept(server_fd, (struct sockaddr *)&client_address, &addrlen);

      if (new_socket >= 0) {
        std::thread t(&MediaServer::handle_client, this, new_socket);
        t.detach();
      } else {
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
      const char *requestSearchQuery =
          "Enter the query to search and download: ";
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