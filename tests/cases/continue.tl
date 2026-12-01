seyal thodakka() -> en32 {
    edu maari i = 0;
    sutru {
        i = i + 1;
        enil i > 10 { niruthu; }
        enil i % 2 == 0 { thodar; }
        kooru(i);
    }
    thirumbu 0;
}
