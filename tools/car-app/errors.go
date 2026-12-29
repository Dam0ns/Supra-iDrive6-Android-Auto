// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import "strings"

// Every error in the window has a number, so that Damian can name it and its place in the code is found at once. A number
// stays with its error for good: new errors get new ones. part is a piece of the text; next is added under "Co teraz"
// where the text itself does not say what to do. The test finds an error without a number.
type errorDef struct{ code, part, next string }

var errorDefs = []errorDef{
	// 1xx: the way to the car
	{"101", "Nie mam programu adb", ""},
	{"102", "Widzę więcej niż jeden telefon", ""},
	{"103", "Telefon czeka na zgodę", ""},
	{"104", "Nie widzę telefonu", ""},
	{"105", "adb nie działa", "Odłącz i podłącz telefon, a potem spróbuj jeszcze raz."},
	{"106", "adb nie otworzył drogi do telefonu", "Odłącz i podłącz telefon, a potem spróbuj jeszcze raz."},
	{"107", "Auto odrzuciło klucz tego laptopa", ""},
	{"108", "nie ma drogi do auta", ""},
	{"109", "Połączenie z autem się zerwało", ""},
	{"120", "Tunel do telefonu nie działa", ""},
	{"121", "Nie mam programu nbt-relay-client", ""},
	{"122", "To nie jest adres serwera", ""},
	{"123", "musi zaczynać się od wss://", ""},
	{"124", "Kod z telefonu to 6 cyfr", ""},
	{"125", "Wpisz adres serwera", ""},
	{"126", "Wpisz token serwera", ""},
	{"127", "Nie mogę uruchomić", "Sprawdź, czy Windows albo antywirus nie zablokował tego pliku."},
	{"128", "Serwer nie odpowiada", ""},
	{"129", "Serwer nie przyjął kodu", ""},
	{"130", "Serwer odrzucił token", ""},
	{"131", "Za dużo złych kodów", ""},
	{"132", "Certyfikat serwera się nie zgadza", ""},
	{"133", "odpowiada coś innego niż serwer tunelu", ""},
	{"134", "Nie mogę połączyć się z serwerem", ""},
	{"135", "Tunel się nie otworzył", "Weź nowy kod z telefonu i spróbuj jeszcze raz."},
	// 2xx: the car
	{"201", "Nie mogę odczytać listy programów w radiu", ""},
	{"202", "ten program zmienia tylko G31", ""},
	{"203", "Nie rozpoznaję tego auta", ""},
	{"204", "Android Auto działa. W menu", ""},
	{"205", "Skrzynia nie jest na P", "Ustaw P i spróbuj jeszcze raz."},
	{"206", "Skrzynia nie jest już na P", "Ustaw P i spróbuj jeszcze raz."},
	{"207", "W radiu jest za mało miejsca", "Niczego nie usuwaj na własną rękę. Pokaż ten błąd Claude."},
	{"208", "Na partycji z menu iDrive jest za mało miejsca", "Niczego nie usuwaj na własną rękę. Pokaż ten błąd Claude."},
	{"209", "To jest X4, a nie G31", ""},
	{"210", "sprawdza tylko paczki dla G31", ""},
	{"211", "zgrywa logi z G31", ""},
	{"212", "Ustawienia zmieniam tylko w G31", ""},
	// 3xx: packages and installing
	{"301", "Paczka ma błędy", "Wybierz inną paczkę albo poproś Claude o nową kopię tej."},
	{"302", "odczytałem", ""},
	{"303", "Android Auto właśnie się uruchomiło", ""},
	{"304", "nie dotarł w całości do radia", ""},
	{"305", "radio wróciło do poprzedniej wersji", ""},
	{"306", "Nie wiem, czy podmiana się udała", ""},
	{"307", "nie zdążyłem ich sprawdzić", ""},
	{"308", "Nie udało się też wrócić do poprzedniej wersji", ""},
	{"309", "W aucie jest z powrotem poprzednia wersja", "Możesz normalnie jechać. Wgraj paczkę jeszcze raz albo pokaż ten błąd Claude."},
	{"311", "Podmiana nie doszła do skutku", ""},
	{"310", "na laptopie nie wyszła. Niczego nie zmieniłem", "Sprawdź, czy na dysku laptopa jest wolne miejsce."},
	// 4xx: logs
	{"401", "Najpierw sprawdź, co jest do zgrania", ""},
	{"402", "nie jest cała, więc niczego nie opróżniłem", "Zgraj logi jeszcze raz."},
	{"403", "Nie mogę opróżnić", "Sprawdź, czy pendrive nie jest zablokowany do zapisu."},
	{"404", "W tym folderze nie ma logów", ""},
	// 5xx: settings
	{"501", "Za dużo ustawień naraz", "Rzadkie opcje przenieś do pliku hud-vector.conf na dole zakładki."},
	{"502", "Nie udało się odczytać ustawień z auta", ""},
	{"503", "Ustawienie nie dotarło w całości", "Spróbuj jeszcze raz."},
	{"504", "Zła wartość", ""},
	{"505", "hud-vector.conf jest za długi", ""},
	{"506", "Nie wszystko się zapisało", "Wczytaj ustawienia ponownie i spróbuj jeszcze raz."},
	{"507", "Ta kopia ustawień jest pusta", ""},
	{"508", "nie zgadza się z kopią", "Przywróć tę kopię jeszcze raz."},
	// 6xx: the roundabout base
	{"601", "Baza rond jest uszkodzona", "Zrób bazę jeszcze raz (update.py w osm-ronda) albo poproś o to Claude."},
	{"602", "Nie mam bazy rond", ""},
	{"603", "Baza rond nie dotarła w całości", "Spróbuj jeszcze raz."},
	{"604", "Plik dróg do rond", "Weź oba pliki (roundabouts.bin i roundabout-ways.bin) z tej samej bazy."},
	// 7xx: this PC and the key
	{"701", "Klucz jest chroniony hasłem", ""},
	{"702", "Nie ma klucza SSH", ""},
	{"703", "Hasło do klucza jest złe", ""},
	{"704", "Nie mogę odczytać klucza", "W zakładce Klucz możesz zrobić nowy."},
	{"705", "Hasło musi mieć co najmniej 8 znaków", ""},
	{"706", "Poczekaj, aż skończy się poprzednie zadanie", ""},
	{"709", "Druga otwarta Wgrywarka", ""},
	{"707", "Teraz nie można przerwać", ""},
	{"708", "Nie ma takiego folderu", ""},
}

func errorFor(text string) errorDef {
	for _, e := range errorDefs {
		if strings.Contains(text, e.part) {
			return e
		}
	}
	return errorDef{code: "900", next: "Tego błędu nie przewidziałem. Skopiuj opis i wyślij go Claude."}
}
