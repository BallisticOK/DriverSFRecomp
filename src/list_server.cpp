// The internet server list as a program. Anyone can run it: it needs no game files.
//   list_server [port]
#include "server_directory.h"

#include <charconv>
#include <cstdio>
#include <cstring>
#include <random>

#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
using Length = int;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
using SOCKET = int;
using Length = socklen_t;
constexpr SOCKET INVALID_SOCKET = -1;
#endif

using namespace driversf::directory;

int main(int count, char** arguments) {
  std::uint16_t port = kPort;
  if (count > 1) {
    const char* end = arguments[1] + std::strlen(arguments[1]);
    const auto [next, error] = std::from_chars(arguments[1], end, port);
    if (count > 2 || error != std::errc{} || next != end || !port) {
      std::fprintf(stderr, "Usage: list_server [port]\n");
      return 2;
    }
  }
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return 1;
#endif
  const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in local{};
  local.sin_family = AF_INET;
  local.sin_port = htons(port);
  if (s == INVALID_SOCKET || bind(s, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0) {
    std::fprintf(stderr, "UDP port %u cannot be opened. Is another list server running?\n", port);
    return 1;
  }
#ifdef _WIN32
  // Without this a refused datagram makes the next receive fail.
  BOOL report = FALSE;
  DWORD returned = 0;
  WSAIoctl(s, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &returned, nullptr, nullptr);
#endif
  std::random_device random;
  const auto number = [&] { return std::uint64_t{random()} << 32 | random(); };
  const auto a = number(), b = number();
  List list(a, b);
  std::printf("Server list on UDP port %u. Press Ctrl+C to stop.\n", port);
  std::fflush(stdout);
  std::size_t shown = 0;
  std::array<std::uint8_t, 512> buffer;
  for (;;) {
    sockaddr_in from{};
    Length size = sizeof(from);
    const auto got = recvfrom(s, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
                              reinterpret_cast<sockaddr*>(&from), &size);
    if (got <= 0) continue;  // Includes datagrams larger than the buffer.
    Endpoint sender;
    std::memcpy(sender.address.data(), &from.sin_addr, 4);
    sender.port = ntohs(from.sin_port);
    const auto answer =
        list.Handle({buffer.data(), static_cast<std::size_t>(got)}, sender, std::chrono::steady_clock::now());
    if (answer) {
      const auto bytes = Encode(*answer);
      sendto(s, reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 0,
             reinterpret_cast<const sockaddr*>(&from), sizeof(from));
    }
    if (list.Size() != shown) {  // Counts only: addresses are never written down.
      shown = list.Size();
      std::printf("%zu open servers\n", shown);
      std::fflush(stdout);
    }
  }
}
