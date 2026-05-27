#include "YTDownloader.h"

#include <array>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

YoutubeDownloader::YoutubeDownloader() {
  std::cout << "Initializing Downloader!\n Program running...\n";
}

std::string YoutubeDownloader::runProgram(std::string search_query) {
  std::vector<std::string> urls;
  // Fetch URLS
  std::stringstream search_command;
  int count = 5;
  search_command
      << "yt-dlp ytsearch" << count << ":\"" << search_query
      << "\" --flat-playlist --print \"%(title)s - %(webpage_url)s\"";
  exec(search_command.str().c_str(), [&](std::string line, int i) {
    std::string extracted_url = fetchURL(line, i);
    if (!extracted_url.empty()) {
      urls.push_back(extracted_url);
    }
    return true;
  });

  // Choose URL
  if (urls.empty()) {
    std::cerr << "Error: No URLs found for the search query.\n";
    return ""; // Abort gracefully
  }

  int choice = 0;
  std::vector<FileData> file_data = classifyFormats(urls[choice].c_str());
  return downloadAudio(file_data, urls[choice].c_str(), AudioQuality::HIGH);
  // downloadVideo(file_data, urls[choice].c_str(), VideoQuality::FHD);
}
template <typename F> void YoutubeDownloader::exec(const char *cmd, F func) {
  std::array<char, 256> buffer;
  std::unique_ptr<FILE, PipeDeleter> pipe(popen(cmd, "r"));
  if (!pipe) {
    throw std::runtime_error("popen() failed!");
  }
  int i = 0;
  // bool bool_var = false;
  while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
    std::string line = buffer.data();
    if (!func(line, i))
      break;
    i++;
  }
}
std::string YoutubeDownloader::fetchURL(std::string line, int i) {
  std::string temp;
  size_t pos = line.find("http");
  if (pos != std::string::npos) {
    temp = line.substr(pos);
    if (temp.back() == '\n') {
      temp.pop_back();
    }
  }
  // std::cout << i << ". " << line;
  // std::cout << "URLS: " << urls.size() << '\n';
  return temp;
}
std::vector<FileData> YoutubeDownloader::classifyFormats(const char *url) {
  std::vector<FileData> data;
  bool dataStarted = false;
  std::stringstream command;
  // command << "yt-dlp " << url << " --extractor-args
  // \"youtube:player_client=tv,web\"" << " --cookies \"youtube_cookies.txt\""
  // << " -F 2>&1";
  command << "yt-dlp " << url << YT_COOKIES << " -F";
  /*std::stringstream command;
  std::string url_string = url;
  std::string video_id = url_string;
      size_t pos = url_string.find("v=");
      if (pos != std::string::npos) {
          video_id = url_string.substr(pos + 2, 11);
      }
  command << "yt-dlp \"ytsearch1:" << video_id << "\" -F 2>&1";
  */
  exec(command.str().c_str(), [&](std::string line, int i) {
    if (line.find("ID") != std::string::npos &&
        line.find("EXT") != std::string::npos) {
      dataStarted = true;
      return true;
    }
    if (line.find("───") != std::string::npos ||
        line.find("---") != std::string::npos) {
      return true;
    }

    if (dataStarted) {
      if (line.find("sb") == 0 || line.find("mhtml") != std::string::npos) {
        return true;
      }

      FileData temp;
      size_t pipe1 = line.find("│");
      if (pipe1 == std::string::npos)
        pipe1 = line.find("|");

      if (pipe1 != std::string::npos) {
        std::string part1 = line.substr(0, pipe1);
        std::string rest = line.substr(pipe1 + 3);

        size_t pipe2 = rest.find("│");
        if (pipe2 == std::string::npos)
          pipe2 = rest.find("|");

        std::string part2, part3;
        if (pipe2 != std::string::npos) {
          part2 = rest.substr(0, pipe2);
          part3 = rest.substr(pipe2 + 3);
        } else {
          part2 = rest;
        }
        std::stringstream ss1(part1);
        ss1 >> temp.format_id >> temp.extension;

        if (part1.find("audio only") != std::string::npos) {
          temp.resolution = "audio";
          temp.is_audio_only = true;
        } else {
          ss1 >> temp.resolution >> temp.fps;
        }
        std::stringstream ss2(part2);
        std::string size_word1;
        ss2 >> size_word1;
        if (size_word1 == "~" || size_word1 == "≈") {
          std::string size_word2;
          ss2 >> size_word2;
          temp.size = size_word1 + " " + size_word2;
        } else {
          temp.size = size_word1;
        }

        temp.raw_info = part3;
        if (part3.find("video only") != std::string::npos) {
          temp.is_video_only = true;
        }

        std::stringstream ss3(part3);
        if (temp.is_audio_only) {
          temp.vcodec = "none";
          std::string dummy1, dummy2;
          ss3 >> dummy1 >> dummy2 >> temp.acodec;
        } else if (temp.is_video_only) {
          ss3 >> temp.vcodec;
          temp.acodec = "none";
        } else {
          ss3 >> temp.vcodec;
        }

        data.push_back(temp);

        std::cout << "Parsed -> ID: " << temp.format_id
                  << " | Res: " << temp.resolution << " | Size: " << temp.size
                  << " | VCodec: " << temp.vcodec << '\n';
      }
    }
    return true;
  });
  return data;
}
std::string YoutubeDownloader::download(const char *url, const char *id,
                                        bool onlyAudio = false) {
  std::stringstream download_command;

  if (onlyAudio)
    download_command << "yt-dlp " << url << YT_COOKIES << " -x -f " << id
                     << " -o \"~/Music/%(title)s.%(ext)s\" 2>&1";
  else
    download_command << "yt-dlp " << url << YT_COOKIES << " -f " << id
                     << " --merge-output-format mp4 -o "
                        "\"~/Videos/%(title)s.%(ext)s\" 2>&1";

  std::string final_path = "";

  exec(download_command.str().c_str(), [&final_path](std::string line, int i) {
    std::cout << line;
    size_t merge_pos = line.find("Merging formats into \"");
    if (merge_pos != std::string::npos) {
      size_t start = merge_pos + 22;
      size_t end = line.rfind("\"");
      if (end != std::string::npos && end > start) {
        final_path = line.substr(start, end - start);
      }
    } else if (line.find("[ExtractAudio] Destination: ") != std::string::npos) {
      final_path = line.substr(line.find("Destination: ") + 13);
    } else if (line.find("has already been downloaded") != std::string::npos) {
      size_t start = line.find("[download] ") + 11;
      size_t end = line.find(" has already");
      if (start != std::string::npos && end != std::string::npos) {
        final_path = line.substr(start, end - start);
      }
    } else if (line.find("[download] Destination: ") != std::string::npos) {
      final_path = line.substr(line.find("Destination: ") + 13);
    }

    if (!final_path.empty() && final_path.back() == '\n') {
      final_path.pop_back();
    }

    return true;
  });
  std::cout << "Final Path: " << final_path << '\n';
  // Can adjust it to only send the Title of the video since remaining location
  // is already known. Will do later.
  return final_path;
}
std::string YoutubeDownloader::downloadAudio(const std::vector<FileData> &datas,
                                             const char *url, AudioQuality q) {
  std::string file_path;
  std::vector<int> audio_indices = findStuff(datas, 2, "audio");

  if (audio_indices.empty()) {
    file_path = download(url, "bestaudio", true);
    return file_path;
  }

  switch (q) {
  case AudioQuality::LOW:
    file_path =
        download(url, datas[audio_indices.front()].format_id.c_str(), true);
    break;
  case AudioQuality::MEDIUM: {
    size_t mid = audio_indices.size() / 2;
    file_path =
        download(url, datas[audio_indices[mid]].format_id.c_str(), true);
    break;
  }
  case AudioQuality::HIGH:
    file_path = download(url, "bestaudio", true);
    break;
  default:
    std::cout
        << "Unknown quality choice. Downloading high quality by default.\n";
    file_path = download(url, "bestaudio", true);
    break;
  }
  // for (int index : audio_indices) {
  //     std::cout << "Size: " << datas[index].size << '\n';
  // }

  // download(url, datas[audio_indices.back()].format_id.c_str(), true);
  return file_path;
}

std::string YoutubeDownloader::downloadVideo(const std::vector<FileData> &datas,
                                             const char *url, VideoQuality q) {
  std::string file_path;
  std::string targetHeight = std::to_string(static_cast<int>(q));
  std::vector<int> video_indices = findStuff(datas, 2, targetHeight);

  std::cout << "Video Formats found for " << targetHeight
            << "p: " << video_indices.size() << '\n';

  if (video_indices.empty()) {
    std::cout
        << "Requested quality not found. Falling back to best available.\n";
    file_path = download(url, "bestvideo+bestaudio");
    return file_path;
  }

  int best_idx = video_indices.back();
  std::stringstream cmd;

  if (datas[best_idx].is_video_only) {
    cmd << datas[best_idx].format_id << "+bestaudio";
  } else {
    cmd << datas[best_idx].format_id;
  }

  // std::cout << "Selected Format: " << datas[best_idx].resolution << " | ID:
  // " << cmd.str() << '\n';

  file_path = download(url, cmd.str().c_str());
  return file_path;
}

std::vector<int>
YoutubeDownloader::findStuff(const std::vector<FileData> &datas, int choice,
                             std::string keyword) {
  std::vector<int> indices;
  std::function<std::string(const FileData &)> getter;
  switch (choice) {
  case 0:
    getter = [](const FileData &d) { return d.format_id; };
    break;
  case 1:
    getter = [](const FileData &d) { return d.extension; };
    break;
  case 2:
    getter = [](const FileData &d) {
      if (d.is_audio_only)
        return std::string("audio");

      std::string height;
      int pos = d.resolution.find('x');
      if (pos != std::string::npos) {
        height = d.resolution.substr(pos + 1);
      }
      return height;
    };
    break;
  case 3:
    getter = [](const FileData &d) { return d.size; };
    break;
  default:
    break;
    ;
  }

  for (size_t i = 0; i < datas.size(); ++i) {
    if (getter(datas[i]).find(keyword) != std::string::npos) {
      indices.push_back(i);
    }
  }

  return indices;
  ;
}