# Сборка образа minibox.
#
# Требование проекта: сборка должна происходить внутри сборки Docker-образа,
# а итоговый образ - быть построен FROM scratch и содержать только один
# файл (исполняемый файл minibox).
#
# Стадия 1 (builder): компиляция статического бинарника.
# Alpine использует musl libc: статическая сборка с ней проста и не
# тянет за собой динамические зависимости (лекция 1, "Статическая vs
# динамическая линковка").
FROM alpine:3.20 AS builder

RUN apk add --no-cache build-base

WORKDIR /src
COPY Makefile ./
COPY src ./src

RUN make

# Стадия 2 (runtime): пустой образ, в него копируется ровно один файл.
FROM scratch

COPY --from=builder /src/build/minibox /minibox

ENTRYPOINT ["/minibox"]
