# BLE AOC 动态链接库 Makefile
#
# 使用方法:
#   make          - 编译动态链接库
#   make static   - 编译静态链接库
#   make example  - 编译示例程序
#   make all      - 编译所有
#   make clean    - 清理
#   make install  - 安装到系统目录

CC = gcc
CFLAGS = -Wall -Wextra -O2 -fPIC
LDFLAGS = -lbluetooth -lpthread

# 源文件
SRC = ble_aoc.c
OBJ = $(SRC:.c=.o)

# 输出文件
LIB_SHARED = libble_aoc.so
LIB_STATIC = libble_aoc.a
LIB_VERSION = 1.0.0
LIB_SONAME = libble_aoc.so.1

# 安装目录
PREFIX ?= /usr/local
LIBDIR = $(PREFIX)/lib
INCDIR = $(PREFIX)/include

# 默认目标: 编译动态库
.PHONY: all shared static example clean install uninstall

shared: $(LIB_SHARED)

static: $(LIB_STATIC)

all: shared static example

# 编译动态链接库
$(LIB_SHARED): $(OBJ)
	$(CC) -shared -Wl,-soname,$(LIB_SONAME) -o $@ $^ $(LDFLAGS)
	ln -sf $(LIB_SHARED) $(LIB_SONAME)
	@echo ""
	@echo "============================================"
	@echo "动态链接库编译完成: $(LIB_SHARED)"
	@echo "============================================"
	@echo ""

# 编译静态链接库
$(LIB_STATIC): $(OBJ)
	ar rcs $@ $^
	@echo ""
	@echo "============================================"
	@echo "静态链接库编译完成: $(LIB_STATIC)"
	@echo "============================================"
	@echo ""

# 编译目标文件
%.o: %.c ble_aoc.h
	$(CC) $(CFLAGS) -c $< -o $@

# 编译示例程序
example: example_master example_slave example_pack

example_master: example_master.c $(LIB_SHARED)
	$(CC) $(CFLAGS) -o $@ $< -L. -lble_aoc -Wl,-rpath,.
	@echo "示例程序编译完成: example_master"

example_slave: example_slave.c $(LIB_SHARED)
	$(CC) $(CFLAGS) -o $@ $< -L. -lble_aoc -Wl,-rpath,.
	@echo "示例程序编译完成: example_slave"

example_pack: example_pack.c $(LIB_SHARED)
	$(CC) $(CFLAGS) -o $@ $< -L. -lble_aoc -Wl,-rpath,.
	@echo "示例程序编译完成: example_pack"

# 安装
install: $(LIB_SHARED) $(LIB_STATIC)
	install -d $(LIBDIR)
	install -d $(INCDIR)
	install -m 644 $(LIB_SHARED) $(LIBDIR)/$(LIB_SHARED).$(LIB_VERSION)
	install -m 644 $(LIB_STATIC) $(LIBDIR)/
	install -m 644 ble_aoc.h $(INCDIR)/
	ln -sf $(LIB_SHARED).$(LIB_VERSION) $(LIBDIR)/$(LIB_SONAME)
	ln -sf $(LIB_SONAME) $(LIBDIR)/$(LIB_SHARED)
	ldconfig
	@echo ""
	@echo "安装完成!"
	@echo "头文件: $(INCDIR)/ble_aoc.h"
	@echo "库文件: $(LIBDIR)/$(LIB_SHARED)"
	@echo ""

# 卸载
uninstall:
	rm -f $(LIBDIR)/$(LIB_SHARED)*
	rm -f $(LIBDIR)/$(LIB_STATIC)
	rm -f $(INCDIR)/ble_aoc.h
	ldconfig
	@echo "卸载完成"

# 清理
clean:
	rm -f $(OBJ) $(LIB_SHARED) $(LIB_STATIC) $(LIB_SONAME)
	rm -f example_master example_slave example_pack
	@echo "清理完成"

# 帮助
help:
	@echo "BLE AOC 动态链接库"
	@echo ""
	@echo "可用目标:"
	@echo "  make          - 编译动态链接库 (libble_aoc.so)"
	@echo "  make static   - 编译静态链接库 (libble_aoc.a)"
	@echo "  make example  - 编译示例程序"
	@echo "  make all      - 编译所有"
	@echo "  make install  - 安装到系统目录 (需要sudo)"
	@echo "  make uninstall- 从系统卸载 (需要sudo)"
	@echo "  make clean    - 清理编译文件"
	@echo ""
	@echo "使用方法 (编译后):"
	@echo "  gcc -o your_app your_app.c -L. -lble_aoc -Wl,-rpath,."
	@echo ""
	@echo "或安装后:"
	@echo "  gcc -o your_app your_app.c -lble_aoc"
	@echo ""
