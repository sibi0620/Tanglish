seyal thodakka() -> en32 {
    edu maari i = 0;
    sutru {
        i = i + 1;
        enil i > 3 { niruthu; }
        edu maari j = 0;
        sutru {
            j = j + 1;
            enil j > 2 { niruthu; }
            kooru(i * 10 + j);
        }
    }
    thirumbu 0;
}
