seyal add(a: en32, b: en32) -> en32 {
    thirumbu a + b;
}

seyal thodakka() -> en32 {
    edu maari i = 0;
    edu maari sum = 0;
    sutru {
        enil i >= 5 { niruthu; }
        edu t = i * 2;
        sum += t;
        i = i + 1;
    }
    kooru(add(sum, 1));
    kooru(-7);
    kooru(!illai);
    thirumbu 0;
}
