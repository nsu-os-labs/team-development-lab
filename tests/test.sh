#!/bin/bash
# Тесты myps. Код возврата: 0 - все прошли, 1 - есть ошибки.

BIN=./myps
failed=0

# check ОПИСАНИЕ ОЖИДАЕМЫЙ_КОД ШАБЛОН АРГУМЕНТЫ...
# Пустой шаблон означает, что вывод не проверяется.
check() {
    local desc=$1 want=$2 pattern=$3
    shift 3
    local out rc
    out=$("$BIN" "$@" 2>&1)
    rc=$?

    if [ "$rc" -ne "$want" ]; then
        echo "FAIL: $desc (код $rc, ожидался $want)"
        failed=1
    elif [ -n "$pattern" ] && ! grep -Eq -- "$pattern" <<< "$out"; then
        echo "FAIL: $desc (в выводе нет '$pattern')"
        failed=1
    else
        echo "ok: $desc"
    fi
}
check "--version" 0 '^myps [0-9]+\.[0-9]+\.[0-9]+$' --version
check "таблица: заголовок"        0 'PID +PPID +S +RSS\(KiB\) +NAME +CMD'
check "таблица: итоговая строка"  0 '^Total: [0-9]+$'
check "-p: свой процесс"          0 "^ *$$ " -p $$
check "-p: ровно один процесс"    0 '^Total: 1$' -p $$
check "-p: нет такого процесса"   3 'не существует процесса' -p 99999999
check "-p: не число"              2 '^usage:' -p abc
check "-s: пустой результат"      0 '^Total: 0$' -s '?'
check "-t: корень дерева"         0 '^1 ' -t
check "-w: ноль недопустим"       2 '^usage:' -w 0
check "неизвестный ключ"          2 'usage:' -z

exit $failed
