CC = C:/msys64/ucrt64/bin/arm-none-eabi-gcc.exe
OBJCOPY = C:/msys64/ucrt64/bin/arm-none-eabi-objcopy.exe
CFLAGS = -mcpu=cortex-m4 -mthumb -Wall -Wextra -O2 -g -Iinc
LDFLAGS = -T linker.ld -nostartfiles -Wl,--gc-sections --specs=nosys.specs

SRCS = src/main.c src/uart.c src/spi.c src/packet.c src/ring_buffer.c src/shell.c src/telemetry.c src/sensor.c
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
