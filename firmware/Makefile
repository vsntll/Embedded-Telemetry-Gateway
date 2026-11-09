CC = C:/msys64/ucrt64/bin/arm-none-eabi-gcc.exe
OBJCOPY = C:/msys64/ucrt64/bin/arm-none-eabi-objcopy.exe
CFLAGS = -mcpu=cortex-m4 -mthumb -Wall -Wextra -O2 -g -Iinc
# Demo key; override with `make HMAC_KEY=...`. Must match GATEWAY_HMAC_KEY on the ground side.
HMAC_KEY ?= dev-only-hmac-key-change-me
CFLAGS += -DHMAC_KEY='"$(HMAC_KEY)"'
LDFLAGS = -T linker.ld -nostartfiles -Wl,--gc-sections --specs=nosys.specs

SRCS = src/main.c src/uart.c src/spi.c src/packet.c src/ring_buffer.c src/shell.c src/telemetry.c src/sensor.c src/crc16.c src/sha256.c
OBJS = $(SRCS:.c=.o)

TARGET = firmware.elf

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	-rm -f src/*.o *.elf
	-del /Q src\*.o *.elf 2>nul
