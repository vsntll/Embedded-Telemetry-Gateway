# Build context: repository root.
FROM debian:bookworm-slim AS firmware
RUN apt-get update && apt-get install -y --no-install-recommends make gcc-arm-none-eabi libnewlib-arm-none-eabi \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src/firmware
COPY firmware/ .
ARG HMAC_KEY=dev-only-hmac-key-change-me
RUN make clean >/dev/null 2>&1; make CC=arm-none-eabi-gcc OBJCOPY=arm-none-eabi-objcopy HMAC_KEY="$HMAC_KEY"

FROM antmicro/renode:latest
WORKDIR /home/developer/gateway
COPY --from=firmware /src/firmware/firmware.elf firmware/firmware.elf
COPY renode/platform.repl renode/platform.resc renode/headless.resc renode/
# 12345 = telemetry (USART2), 12347 = shell (USART1)
EXPOSE 12345 12347
CMD ["renode", "--disable-xwt", "--port", "1234", "renode/headless.resc"]
