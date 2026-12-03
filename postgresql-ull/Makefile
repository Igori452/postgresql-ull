EXTENSION   = ull
MODULE_big  = ull
OBJS        = pg_ull.o src/UltraLogLog.o
DATA        = ull--1.0.sql

PG_CPPFLAGS = -I$(CURDIR)/include -I$(shell pg_config --includedir-server) -std=c++20 -O3 -march=native
PG_CXXFLAGS = -std=c++20 -O3 -march=native

PG_CONFIG   = pg_config
PGXS       := $(shell $(PG_CONFIG) --pgxs)
include $(PGXS)