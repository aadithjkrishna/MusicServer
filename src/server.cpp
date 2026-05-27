#include <algorithm>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <iostream>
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
    for (auto &f : files) {
      if (f.full_path.find(query) != std::string::npos) {
        return &f;
      }
      else {

      }
    }
    return nullptr;
  }
  void addFile() {

  }
};

struct FileInfo {
  long long filesize;
  char extension[10];
  char title[110];
};

void fetchURLS(const char *query) {
  std::cout << "Fetched URLS for " << query << '\n';
  // Immediately classify Formats
}

void send_file(int socket, std::string filename) {
  FileInfo info = {0};
  memset(&info, 0, sizeof(info));

  struct stat st;
  // Check if path exists AND if it's a regular file (not a folder)
  if (stat(filename.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
    std::cout << "Error: " << filename << " is not a valid file.\n";
    info.filesize = -1;
    send(socket, &info, sizeof(info), 0); // Still send 128 bytes
    return;
  }

  int file_fd = open(filename.c_str(), O_RDONLY);
  if (file_fd < 0) {
    info.filesize = -1;
    send(socket, &info, sizeof(info), 0);
    return;
  }

  // Fill the real data
  info.filesize = st.st_size;
  size_t dot_pos = filename.find_last_of(".");
  if (dot_pos != std::string::npos) {
    std::string title = filename.substr(0, dot_pos);
    std::string ext = filename.substr(dot_pos);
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

void handleQuery(std::string query) {}

void handle_client(int socket) {
  while (true) {
    const char *requestSearchQuery = "Enter the query to search and download";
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

    char *searchQuery = buffer;

    fetchURLS(searchQuery);

    send_file(socket, "01. Starboy.flac");
  }
  close(socket);
}

int main() {
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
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

  int new_socket;
  struct sockaddr_in client_address = {0};
  socklen_t addrlen = sizeof(client_address);

  while (true) {

    new_socket =
        accept(server_fd, (struct sockaddr *)&client_address, &addrlen);

    if (new_socket >= 0) {
      std::thread t(handle_client, new_socket);
      t.detach();
    }
  }

  close(server_fd);

  return 0;
}
