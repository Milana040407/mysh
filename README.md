# mysh

Учебный командный интерпретатор UNIX/Linux на C23.

## Сборка

```sh
make
make debug
make clean
```

## Запуск

```sh
./mysh
./mysh -c 'echo hello | wc -c'
printf 'pwd\necho done\n' | ./mysh
```

Отладочные режимы (одна строка подаётся через stdin):

```sh
echo 'echo "hello world" | wc -c' | ./mysh --dump-tokens
echo 'echo hello | wc -c' | ./mysh --dump-ast
```

Реализованы лексика, базовый синтаксис, перенаправления, конвейеры,
подоболочки, фоновые процессы и встроенные команды `cd`, `pwd`, `echo`,
`help`, `exit`, `wait`.
