#include <csignal>

#include "media_server.h"

MediaServer *global_server = nullptr;

void handle_sigint(int sig) {
  std::cout << "\nCaught signal " << sig << " (Ctrl+C). Shutting down...\n";
  if (global_server) {
    global_server->is_running = false;

    if (global_server->server_fd != -1) {
      shutdown(global_server->server_fd, SHUT_RDWR);
      close(global_server->server_fd);
      global_server->server_fd = -1;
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
