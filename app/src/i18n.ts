import { signal } from "@preact/signals";
import type { Locale } from "./api";

const de = {
  "app.name": "SmartBell",
  "app.loading": "Einen Moment …",

  "login.title": "Dein Wecker wartet.",
  "login.text": "Melde dich mit Face ID oder Touch ID an.",
  "login.button": "Anmelden",
  "login.noAccount": "Noch kein Zugang? Lass dir von deinen Eltern eine Einladung schicken.",

  "invite.title": "Hallo {nickname}!",
  "invite.text": "Du bist zur Familie {family} eingeladen. Leg jetzt deinen Zugang an, dann meldest du dich ab sofort mit Face ID an.",
  "invite.button": "Zugang anlegen",
  "invite.expires": "Die Einladung gilt bis {date}.",
  "invite.invalid": "Diese Einladung gibt es nicht. Frag nach einem neuen Link.",
  "invite.used": "Diese Einladung wurde schon benutzt. Melde dich einfach an oder frag nach einem neuen Link.",
  "invite.expired": "Diese Einladung ist abgelaufen. Frag nach einem neuen Link.",
  "invite.toLogin": "Zur Anmeldung",

  "setup.title": "SmartBell einrichten",
  "setup.text": "Lege die erste Familie an. Du wirst ihr Admin und kannst danach alle anderen einladen.",
  "setup.token": "Einrichtungscode",
  "setup.tokenHint": "Steht in den GitHub-Secrets unter SMARTBELL_SETUP_TOKEN.",
  "setup.family": "Name der Familie",
  "setup.nickname": "Dein Spitzname",
  "setup.button": "Familie anlegen",

  "home.greeting.morning": "Guten Morgen, {nickname}",
  "home.greeting.day": "Hallo, {nickname}",
  "home.greeting.evening": "Guten Abend, {nickname}",
  "home.family": "Familie verwalten",
  "home.platform": "Alle Familien",
  "home.profile": "Mein Profil",
  "home.language": "Sprache",
  "home.devices": "Meine Geräte",
  "home.devicesHint": "Mit diesen Geräten kannst du dich anmelden.",
  "home.deviceAdded": "Hinzugefügt am {date}",
  "home.deviceRemove": "Entfernen",
  "home.deviceRemoveConfirm": "Dieses Gerät entfernen? Damit kannst du dich dort nicht mehr anmelden.",
  "home.logout": "Abmelden",

  "family.title": "Familie {family}",
  "family.back": "Zurück",
  "family.members": "Mitglieder",
  "family.you": "Du",
  "family.roleAdmin": "Admin",
  "family.roleMember": "Mitglied",
  "family.devices": "{count} Geräte",
  "family.device": "1 Gerät",
  "family.clocks": "{count} Wecker",
  "family.noDevice": "Noch nicht angemeldet",
  "family.pending": "Einladung offen bis {date}",
  "family.add": "Jemanden einladen",
  "family.nickname": "Spitzname",
  "family.nicknameHint": "Nur den Spitznamen, keinen echten Namen. Er ist später für andere sichtbar.",
  "family.makeAdmin": "Darf die Familie verwalten (Admin)",
  "family.addButton": "Einladung erstellen",
  "family.invite": "Neue Einladung",
  "family.cancelInvite": "Einladung zurückziehen",
  "family.signOut": "Überall abmelden",
  "family.signOutConfirm": "{nickname} wird auf allen Geräten abgemeldet und braucht eine neue Einladung. Weiter?",
  "family.toAdmin": "Zum Admin machen",
  "family.toMember": "Admin-Rechte entfernen",
  "family.remove": "Aus der Familie entfernen",
  "family.removeConfirm": "{nickname} und alles, was dazugehört, wird gelöscht. Weiter?",

  "sheet.title": "Einladung für {nickname}",
  "sheet.text": "Öffne den Link auf dem iPhone oder iPad von {nickname}, oder scanne den Code mit der Kamera.",
  "sheet.share": "Teilen",
  "sheet.copy": "Link kopieren",
  "sheet.copied": "Kopiert",
  "sheet.close": "Fertig",

  "platform.title": "Alle Familien",
  "platform.members": "{count} Mitglieder",
  "platform.add": "Neue Familie",
  "platform.addHint": "Zum Beispiel für einen SmartBell als Geschenk. Die Eltern werden Admin ihrer Familie.",
  "platform.name": "Name der Familie",
  "platform.adminNickname": "Spitzname des Admins",
  "platform.addButton": "Familie anlegen",


  "clocks.title": "Meine Wecker",
  "clocks.titleOf": "Wecker von {nickname}",
  "clocks.empty": "Noch kein Wecker verbunden.",
  "clocks.connect": "Wecker verbinden",
  "clocks.connectFor": "Wecker für {nickname} verbinden",
  "clocks.online": "Verbunden",
  "clocks.offline": "Gerade nicht verbunden",
  "clocks.alarms": "{count} Weckzeiten",
  "clocks.alarm": "1 Weckzeit",

  "pair.title": "Wecker verbinden",
  "pair.text": "Schalte den Wecker ein. Er zeigt einen Code mit sechs Ziffern.",
  "pair.code": "Code vom Wecker",
  "pair.name": "Name für den Wecker",
  "pair.nameHint": "Zum Beispiel „Nachttisch“ oder „Zimmer oben“.",
  "pair.button": "Verbinden",
  "pair.done": "Verbunden! Der Wecker gehört jetzt {nickname}.",
  "pair.simulator": "Noch kein Wecker zur Hand? Probier den Simulator aus.",

  "device.alarms": "Weckzeiten",
  "device.noAlarms": "Noch keine Weckzeit. Stell die erste ein.",
  "device.add": "Weckzeit hinzufügen",
  "device.settings": "Einstellungen",
  "device.rename": "Umbenennen",
  "device.save": "Speichern",
  "device.unpair": "Wecker trennen",
  "device.unpairConfirm": "Der Wecker vergisst alle Weckzeiten und zeigt wieder einen Code. Weiter?",
  "device.version": "Software {version}",

  "alarm.new": "Neue Weckzeit",
  "alarm.edit": "Weckzeit ändern",
  "alarm.time": "Uhrzeit",
  "alarm.days": "An welchen Tagen?",
  "alarm.daysHint": "Kein Tag gewählt heißt: klingelt einmal.",
  "alarm.schooldays": "Schultage",
  "alarm.everyday": "Jeden Tag",
  "alarm.label": "Name",
  "alarm.labelHint": "Erscheint auf dem Wecker, wenn er klingelt.",
  "alarm.sound": "Klang",
  "alarm.listen": "Anhören",
  "alarm.snooze": "Schlummern",
  "alarm.snoozeMinutes": "{count} Minuten",
  "alarm.save": "Speichern",
  "alarm.delete": "Löschen",
  "alarm.cancel": "Abbrechen",
  "alarm.on": "An",

  "sound.chime": "Glocke",
  "sound.birds": "Vögel",
  "sound.beep": "Piepen",

  "days.once": "Einmal",
  "days.everyday": "Jeden Tag",
  "days.weekdays": "Montag bis Freitag",
  "days.weekend": "Am Wochenende",
  "days.short": "Mo,Di,Mi,Do,Fr,Sa,So",
  "days.long": "Montag,Dienstag,Mittwoch,Donnerstag,Freitag,Samstag,Sonntag",

  "error.pairing_code_invalid": "Diesen Code kennt kein Wecker. Schau noch mal auf das Display.",
  "error.too_many_attempts": "Zu viele falsche Codes. Warte eine Viertelstunde.",
  "error.too_many_alarms": "Mehr als 16 Weckzeiten gehen nicht.",
  "error.unauthorized": "Du bist nicht mehr angemeldet.",
  "error.forbidden": "Das darfst du nicht.",
  "error.not_found": "Das gibt es nicht mehr.",
  "error.invalid_input": "Bitte prüf deine Eingabe. Spitznamen haben 2 bis 24 Zeichen, nur Buchstaben, Zahlen, Leerzeichen, - und _.",
  "error.nickname_taken": "Diesen Spitznamen gibt es schon. Probier einen anderen.",
  "error.setup_done": "SmartBell ist schon eingerichtet.",
  "error.setup_token_invalid": "Der Einrichtungscode stimmt nicht.",
  "error.verification_failed": "Das hat nicht geklappt. Versuch es noch einmal.",
  "error.last_passkey": "Das ist dein letztes Gerät. Es kann nicht entfernt werden.",
  "error.cannot_change_self": "Das geht bei dir selbst nicht.",
  "error.cancelled": "Abgebrochen.",
  "error.unsupported": "Dieses Gerät kann keine Passkeys. Nimm ein iPhone oder iPad mit Face ID oder Touch ID.",
  "error.server_error": "Da ist etwas schiefgegangen. Versuch es gleich noch einmal.",
};

type Key = keyof typeof de;

const en: Record<Key, string> = {
  "app.name": "SmartBell",
  "app.loading": "One moment …",

  "login.title": "Your alarm clock is waiting.",
  "login.text": "Sign in with Face ID or Touch ID.",
  "login.button": "Sign in",
  "login.noAccount": "No access yet? Ask your parents to send you an invitation.",

  "invite.title": "Hi {nickname}!",
  "invite.text": "You are invited to the {family} family. Set up your access now, and from then on you sign in with Face ID.",
  "invite.button": "Set up access",
  "invite.expires": "This invitation is valid until {date}.",
  "invite.invalid": "This invitation does not exist. Ask for a new link.",
  "invite.used": "This invitation has already been used. Just sign in, or ask for a new link.",
  "invite.expired": "This invitation has expired. Ask for a new link.",
  "invite.toLogin": "Go to sign in",

  "setup.title": "Set up SmartBell",
  "setup.text": "Create the first family. You become its admin and can invite everyone else afterwards.",
  "setup.token": "Setup code",
  "setup.tokenHint": "It is in the GitHub secrets as SMARTBELL_SETUP_TOKEN.",
  "setup.family": "Family name",
  "setup.nickname": "Your nickname",
  "setup.button": "Create family",

  "home.greeting.morning": "Good morning, {nickname}",
  "home.greeting.day": "Hi, {nickname}",
  "home.greeting.evening": "Good evening, {nickname}",
  "home.family": "Manage family",
  "home.platform": "All families",
  "home.profile": "My profile",
  "home.language": "Language",
  "home.devices": "My devices",
  "home.devicesHint": "You can sign in with these devices.",
  "home.deviceAdded": "Added on {date}",
  "home.deviceRemove": "Remove",
  "home.deviceRemoveConfirm": "Remove this device? You will not be able to sign in with it anymore.",
  "home.logout": "Sign out",

  "family.title": "{family} family",
  "family.back": "Back",
  "family.members": "Members",
  "family.you": "You",
  "family.roleAdmin": "Admin",
  "family.roleMember": "Member",
  "family.devices": "{count} devices",
  "family.device": "1 device",
  "family.clocks": "{count} clocks",
  "family.noDevice": "Not signed in yet",
  "family.pending": "Invitation open until {date}",
  "family.add": "Invite someone",
  "family.nickname": "Nickname",
  "family.nicknameHint": "Only a nickname, not a real name. Others will be able to see it later.",
  "family.makeAdmin": "Can manage the family (admin)",
  "family.addButton": "Create invitation",
  "family.invite": "New invitation",
  "family.cancelInvite": "Withdraw invitation",
  "family.signOut": "Sign out everywhere",
  "family.signOutConfirm": "{nickname} will be signed out on all devices and needs a new invitation. Continue?",
  "family.toAdmin": "Make admin",
  "family.toMember": "Remove admin rights",
  "family.remove": "Remove from family",
  "family.removeConfirm": "{nickname} and everything that belongs to them will be deleted. Continue?",

  "sheet.title": "Invitation for {nickname}",
  "sheet.text": "Open the link on {nickname}'s iPhone or iPad, or scan the code with the camera.",
  "sheet.share": "Share",
  "sheet.copy": "Copy link",
  "sheet.copied": "Copied",
  "sheet.close": "Done",

  "platform.title": "All families",
  "platform.members": "{count} members",
  "platform.add": "New family",
  "platform.addHint": "For example for a SmartBell given as a present. The parents become admins of their family.",
  "platform.name": "Family name",
  "platform.adminNickname": "Admin's nickname",
  "platform.addButton": "Create family",


  "clocks.title": "My clocks",
  "clocks.titleOf": "{nickname}'s clocks",
  "clocks.empty": "No clock connected yet.",
  "clocks.connect": "Connect a clock",
  "clocks.connectFor": "Connect a clock for {nickname}",
  "clocks.online": "Connected",
  "clocks.offline": "Not connected right now",
  "clocks.alarms": "{count} alarms",
  "clocks.alarm": "1 alarm",

  "pair.title": "Connect a clock",
  "pair.text": "Switch on the clock. It shows a code with six digits.",
  "pair.code": "Code from the clock",
  "pair.name": "Name for the clock",
  "pair.nameHint": "For example “Bedside” or “Upstairs”.",
  "pair.button": "Connect",
  "pair.done": "Connected! The clock now belongs to {nickname}.",
  "pair.simulator": "No clock at hand? Try the simulator.",

  "device.alarms": "Alarms",
  "device.noAlarms": "No alarms yet. Set the first one.",
  "device.add": "Add alarm",
  "device.settings": "Settings",
  "device.rename": "Rename",
  "device.save": "Save",
  "device.unpair": "Disconnect clock",
  "device.unpairConfirm": "The clock forgets all alarms and shows a code again. Continue?",
  "device.version": "Software {version}",

  "alarm.new": "New alarm",
  "alarm.edit": "Change alarm",
  "alarm.time": "Time",
  "alarm.days": "On which days?",
  "alarm.daysHint": "No day selected means: rings once.",
  "alarm.schooldays": "School days",
  "alarm.everyday": "Every day",
  "alarm.label": "Name",
  "alarm.labelHint": "Shown on the clock when it rings.",
  "alarm.sound": "Sound",
  "alarm.listen": "Listen",
  "alarm.snooze": "Snooze",
  "alarm.snoozeMinutes": "{count} minutes",
  "alarm.save": "Save",
  "alarm.delete": "Delete",
  "alarm.cancel": "Cancel",
  "alarm.on": "On",

  "sound.chime": "Chime",
  "sound.birds": "Birds",
  "sound.beep": "Beep",

  "days.once": "Once",
  "days.everyday": "Every day",
  "days.weekdays": "Monday to Friday",
  "days.weekend": "Weekends",
  "days.short": "Mon,Tue,Wed,Thu,Fri,Sat,Sun",
  "days.long": "Monday,Tuesday,Wednesday,Thursday,Friday,Saturday,Sunday",

  "error.pairing_code_invalid": "No clock shows this code. Check the display again.",
  "error.too_many_attempts": "Too many wrong codes. Wait a quarter of an hour.",
  "error.too_many_alarms": "A clock can have at most 16 alarms.",
  "error.unauthorized": "You are no longer signed in.",
  "error.forbidden": "You are not allowed to do that.",
  "error.not_found": "This does not exist anymore.",
  "error.invalid_input": "Please check your input. Nicknames have 2 to 24 characters: letters, numbers, spaces, - and _.",
  "error.nickname_taken": "This nickname is already taken. Try another one.",
  "error.setup_done": "SmartBell is already set up.",
  "error.setup_token_invalid": "The setup code is wrong.",
  "error.verification_failed": "That did not work. Try again.",
  "error.last_passkey": "This is your last device. It cannot be removed.",
  "error.cannot_change_self": "You cannot do that to yourself.",
  "error.cancelled": "Cancelled.",
  "error.unsupported": "This device cannot use passkeys. Use an iPhone or iPad with Face ID or Touch ID.",
  "error.server_error": "Something went wrong. Try again in a moment.",
};

const dictionaries: Record<Locale, Record<Key, string>> = { de, en };

function deviceLocale(): Locale {
  return navigator.language.toLowerCase().startsWith("de") ? "de" : "en";
}

export const locale = signal<Locale>(deviceLocale());

export function setLocale(next: Locale | null) {
  locale.value = next ?? deviceLocale();
  document.documentElement.lang = locale.value;
}

export function t(key: Key, params: Record<string, string | number> = {}): string {
  const text = dictionaries[locale.value][key] ?? key;
  return text.replace(/\{(\w+)\}/g, (_, name: string) => String(params[name] ?? ""));
}

export function errorText(code: string): string {
  const key = `error.${code}` as Key;
  return key in de ? t(key) : t("error.server_error");
}

export function formatDate(ms: number): string {
  return new Intl.DateTimeFormat(locale.value, { day: "numeric", month: "long" }).format(ms);
}

/** "Montag bis Freitag", "Mo, Mi, Fr", "Einmal" … for a weekday bitmask. */
export function daysText(days: number): string {
  if (days === 0) return t("days.once");
  if (days === 0x7f) return t("days.everyday");
  if (days === 0x1f) return t("days.weekdays");
  if (days === 0x60) return t("days.weekend");
  const short = t("days.short").split(",");
  return short.filter((_, i) => days & (1 << i)).join(", ");
}
