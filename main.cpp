#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

static std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

static std::string get_header(const std::string& req, const std::string& key) {
    std::istringstream in(req);
    std::string line;
    std::string lower_key = key;
    for (char& c : lower_key) c = (char)std::tolower((unsigned char)c);

    while (std::getline(in, line)) {
        if (line.size() < key.size() + 1) continue;
        auto pos = line.find(':');
        if (pos == std::string::npos) continue;

        std::string name = line.substr(0, pos);
        for (char& c : name) c = (char)std::tolower((unsigned char)c);

        if (name == lower_key) return trim(line.substr(pos + 1));
    }
    return "";
}

static std::string first_ip_from_xff(const std::string& xff) {
    auto comma = xff.find(',');
    std::string first = trim(comma == std::string::npos ? xff : xff.substr(0, comma));
    return first;
}

static std::string peer_ip_from_sockaddr(const sockaddr_storage& addr) {
    char buf[INET6_ADDRSTRLEN] = {0};

    if (addr.ss_family == AF_INET) {
        auto* a = (const sockaddr_in*)&addr;
        inet_ntop(AF_INET, &(a->sin_addr), buf, sizeof(buf));
        return buf;
    }
    if (addr.ss_family == AF_INET6) {
        auto* a = (const sockaddr_in6*)&addr;
        inet_ntop(AF_INET6, &(a->sin6_addr), buf, sizeof(buf));
        return buf;
    }
    return "unknown";
}

int main() {
    const int port = 8080;

    int server_fd = socket(AF_INET6, SOCK_STREAM, 0);
    if (server_fd < 0) {
        std::cerr << "socket() failed\n";
        return 1;
    }

    int yes = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    // Allow both IPv4 and IPv6 on the same socket where supported.
    int v6only = 0;
    setsockopt(server_fd, IPPROTO_IPV6, IPV6_V6ONLY, &v6only, sizeof(v6only));

    sockaddr_in6 addr{};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any;
    addr.sin6_port = htons(port);

    if (bind(server_fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        std::cerr << "bind() failed\n";
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 64) < 0) {
        std::cerr << "listen() failed\n";
        close(server_fd);
        return 1;
    }

    std::cout << "Listening on port " << port << "\n";

    while (true) {
        sockaddr_storage client_addr{};
        socklen_t client_len = sizeof(client_addr);

        int client_fd = accept(server_fd, (sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) continue;

        char req_buf[8192];
        ssize_t n = recv(client_fd, req_buf, sizeof(req_buf) - 1, 0);
        if (n <= 0) {
            close(client_fd);
            continue;
        }
        req_buf[n] = '\0';
        std::string request(req_buf);

        std::string ip = get_header(request, "X-Forwarded-For");
        if (!ip.empty()) {
            ip = first_ip_from_xff(ip);
        } else {
            ip = peer_ip_from_sockaddr(client_addr);
        }

        std::string body = "Hello " + ip + "\n";
        std::ostringstream resp;
        resp << "HTTP/1.1 200 OK\r\n"
             << "Content-Type: text/plain\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: close\r\n"
             << "\r\n"
             << body;

        std::string out = resp.str();
        send(client_fd, out.c_str(), out.size(), 0);
        close(client_fd);
    }

    close(server_fd);
    return 0;
}