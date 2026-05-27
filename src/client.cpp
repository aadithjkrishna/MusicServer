#include <arpa/inet.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

struct FileInfo {
  long long filesize;
  char extension[10];
  char title[110];
};

const int BUFFER_SIZE = 128 * 1024;

bool read_all(int socket, void *buffer, size_t size) {
  char *ptr = (char *)buffer;
  while (size > 0) {
    int r = read(socket, ptr, size);
    if (r <= 0)
      return false;
    ptr += r;
    size -= r;
  }
  return true;
}

void receive_file(int socket) {
  FileInfo info;
  if (!read_all(socket, &info, sizeof(info)))
    return;

  if (info.filesize == -1) {
    std::cout << "Server reported: File not found or invalid.\n";
    return;
  }

  std::stringstream filename;
  filename << "./files/" << info.title << info.extension;

  // Create the directory if it's missing!
  std::filesystem::create_directories("./files");

  std::ofstream file(filename.str(), std::ios::binary);
  char file_buffer[BUFFER_SIZE];
  long long total_received = 0;
  long long last_received = 0;

  auto start_time = std::chrono::steady_clock::now();
  auto last_update_time = start_time;

  std::cout << "Downloading: " << filename.str() << " ("
            << (info.filesize / (1024.0 * 1024 * 1024)) << " GB)\n";

  while (total_received < info.filesize) {
    long long to_read = std::min((long long)sizeof(file_buffer),
                                 info.filesize - total_received);
    int bytes_received = read(socket, file_buffer, to_read);
    if (bytes_received <= 0)
      break;

    file.write(file_buffer, bytes_received);
    total_received += bytes_received;

    // Check if 1 second has passed
    auto current_time = std::chrono::steady_clock::now();
    std::chrono::duration<double> elapsed = current_time - last_update_time;

    if (elapsed.count() >= 1.0 || total_received == info.filesize) {
      double speed = (total_received - last_received) / (1024.0 * 1024.0) /
                     elapsed.count(); // MB/s
      float progress = (total_received * 100.0f / info.filesize);

      std::printf(
          "\rProgress: %.2f%% | Speed: %.2f MB/s | Received: %.2f/%.2f GB   ",
          progress, speed, total_received / (1024.0 * 1024 * 1024),
          info.filesize / (1024.0 * 1024 * 1024));
      std::fflush(stdout);

      last_update_time = current_time;
      last_received = total_received;
    }
  }
  std::cout << "\nFinished in "
            << std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::steady_clock::now() - start_time)
                   .count()
            << "s\n";
  file.close();
}

int main() {
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd == -1)
    std::cout << "Socket creation failed!\n";
  struct sockaddr_in serv_addr = {0};
  serv_addr.sin_family = AF_INET;
  serv_addr.sin_port = htons(8080);
  const char *serverIP = "127.0.0.1";
  if (inet_pton(AF_INET, serverIP, &serv_addr.sin_addr) <= 0) {
    std::cout << "Invalid address/ Address not supported" << std::endl;
    return -1;
  }
  if (connect(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) ==
      -1) {
    std::cout << "Connecting to server failed!\n";
  }

  {
    char buffer[1024] = {0};
    int valread = read(server_fd, buffer, 1024);

    if (valread <= 0)
      return -1;
    std::cout << "Server sent: " << buffer << '\n';

    std::string query;
    std::getline(std::cin >> std::ws, query);
    send(server_fd, query.c_str(), query.length(), 0);
    receive_file(server_fd);
  }

  // sleep(1);

  close(server_fd);

  return 0;
}