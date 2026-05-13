FROM gcc:14-bookworm AS build
WORKDIR /app

COPY main.cpp .

RUN g++ -std=c++17 -O2 -Wall -Wextra -pedantic \
    -static-libstdc++ -static-libgcc \
    main.cpp -o hello-ip-server

FROM gcc:14-bookworm
WORKDIR /app

COPY --from=build /app/hello-ip-server .

EXPOSE 8080

CMD ["./hello-ip-server"]