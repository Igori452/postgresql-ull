# Переменные окружения для запуска контейнера
DB_USER=test_user
DB_PASSWORD=test_password
DB_NAME=test_db
CONTAINER_NAME=pg-test-container
IMAGE_NAME=pg-test
PORT=5432

.PHONY: build run connect stop start clean restart rebuild init-so bench-so bench-so-add

# Сборка чистого образа без секретов
build:
	docker build -t $(IMAGE_NAME) .

# Запуск контейнера с передачей ENV переменных
run:
	docker run -d \
		--name $(CONTAINER_NAME) \
		--shm-size=2g \
		-p $(PORT):5432 \
		-e POSTGRES_USER=$(DB_USER) \
		-e POSTGRES_PASSWORD=$(DB_PASSWORD) \
		-e POSTGRES_DB=$(DB_NAME) \
		-v $(CURDIR)/tests/csv_generator:/tmp \
		$(IMAGE_NAME) \
		-c shared_buffers=2GB \
		-c work_mem=64MB

# Подключение к контейнеру
connect:
	docker exec -it $(CONTAINER_NAME) psql -U $(DB_USER) -d $(DB_NAME)

# Остановить контейнер
stop:
	docker stop $(CONTAINER_NAME) || true

# Запустить контейнер
start:
	docker start $(CONTAINER_NAME)

# Удалить контейнер
clean: stop
	docker rm $(CONTAINER_NAME) || true

# Перезапуск (очистка и новый запуск)
restart: clean run

# Пересборка контейнера (очистка, новая сборка и запуск)
rebuild: clean build run

# Инициализации базы данных (тербует собранные расширения)
init-so:
	docker exec -i $(CONTAINER_NAME) psql -U $(DB_USER) -d postgres -c "DROP DATABASE IF EXISTS stackoverflow;"
	docker exec -i $(CONTAINER_NAME) psql -U $(DB_USER) -d postgres -c "CREATE DATABASE stackoverflow;"
	docker exec -i $(CONTAINER_NAME) psql -U $(DB_USER) -d stackoverflow < tests/sql/init_so_schema.sql

# Перезапись файла результатов
bench-so:
	docker exec -i $(CONTAINER_NAME) psql -U $(DB_USER) -d stackoverflow < tests/sql/benchmark_so.sql > results_so.txt

# Дописывание нового прогона в конец файла
bench-so-add:
	docker exec -i $(CONTAINER_NAME) psql -U $(DB_USER) -d stackoverflow < tests/sql/benchmark_so.sql >> results_so.txt
