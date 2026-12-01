// Vanakkam ulagam - Tanglish (M0)
// Syntaadhu: seyal (fn), edu (let), maari (mut), maradha (const),
// en*/uen* ints, boolium (bool), inmai (void).

veli "C" seyal printf(fmt: c_soll, ...) -> en32;

seyal vanakkam(peyar: soll) -> soll {
    thirumbu "Vanakkam, " + peyar + "!";
}

seyal thodakka() -> en32 {
    edu maari peyar = "Ulagam";
    edu maradha n = 5;
    edu maari x : en32 = 123;

    kooru(vanakkam(peyar));
    kooru("n = 5");
    kooru(x);

    enil n >= 3 {
        kooru("n is big");
    } illayenil {
        kooru("n is small");
    }

    enil x == 123 {
        kooru("x is 123");
    }

    printf(c"printf says x = %d\n", x);
    thirumbu 0;
}
