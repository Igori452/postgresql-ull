FROM postgres:16 AS hll-builder

# Установка инструментов сборки и заголовочных файлов
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        postgresql-server-dev-16 \
        ca-certificates \
        git \
    && rm -rf /var/lib/apt/lists/*

# Клонирование и компиляция postgresql-hll
RUN git clone --depth 1 https://github.com/citusdata/postgresql-hll.git /tmp/postgresql-hll \
    && cd /tmp/postgresql-hll \
    && make \
    && make install

FROM postgres:16

RUN apt-get update && apt-get install -y --no-install-recommends \
        wget \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Копирование собранных артефактов HLL из этапа сборки
COPY --from=hll-builder /usr/share/postgresql/16/extension/hll.control /usr/share/postgresql/16/extension/
COPY --from=hll-builder /usr/share/postgresql/16/extension/hll--*.sql /usr/share/postgresql/16/extension/
COPY --from=hll-builder /usr/lib/postgresql/16/lib/hll.so /usr/lib/postgresql/16/lib/

# Копирование файлов расширения (control, sql, so)
COPY postgresql-ull/ /tmp/postgresql-ull/
RUN cp /tmp/postgresql-ull/*.control $(pg_config --sharedir)/extension/ && \
    cp /tmp/postgresql-ull/*.sql $(pg_config --sharedir)/extension/ && \
    cp /tmp/postgresql-ull/*.so $(pg_config --pkglibdir)/ && \
    rm -rf /tmp/postgresql-ull/

EXPOSE 5432