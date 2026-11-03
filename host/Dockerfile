FROM gcc:14 AS build
WORKDIR /src
COPY tcp_bridge.c .
RUN gcc -O2 -Wall -Wextra -o tcp_bridge tcp_bridge.c

FROM debian:bookworm-slim
COPY --from=build /src/tcp_bridge /usr/local/bin/tcp_bridge
USER nobody
EXPOSE 12346
CMD ["tcp_bridge"]
