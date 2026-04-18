#pragma once
#include <array>
#include <cstdio>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

enum class AudioQuality { LOW, MEDIUM, HIGH };
enum class VideoQuality {
  Lowest = 144,
  Lower = 240,
  Low = 360,
  SD = 480,
  HD = 720,
  FHD = 1080,
  QHD = 1440,
  UHD = 2160,
  FUHD = 4320
};

struct PipeDeleter {
  void operator()(FILE *p) const { pclose(p); }
};

struct FileData {
  std::string format_id, extension, resolution, size;
  std::string fps, vcodec, acodec, raw_info;
  bool is_audio_only = false;
  bool is_video_only = false;
};

class YoutubeDownloader {
public:
  YoutubeDownloader();
  std::string runProgram(std::string);
private:
  // const std::string YT_COOKIES = " --cookies-from-browser firefox ";
  const std::string YT_COOKIES = " --cookies youtube_cookies.txt ";
  template <typename F> void exec(const char*, F);
  std::string fetchURL(std::string, int);
  std::vector<FileData> classifyFormats(const char*);
  std::string download(const char*, const char*, bool);
  std::string downloadAudio(const std::vector<FileData>&, const char*, AudioQuality);
  std::string downloadVideo(const std::vector<FileData>&, const char*, VideoQuality);
  std::vector<int> findStuff(const std::vector<FileData>&, int, std::string);
protected:
};