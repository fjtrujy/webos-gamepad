import {derived,writable} from "svelte/store";
import type {ProfileStorage} from "./profiles";

export type Language="en"|"es";
export const LANGUAGE_KEY="webos-gamepad.language.v1";
const spanish={
  "Gamepad Manager":"Gestor de mandos",
  "Retry":"Reintentar",
  "No known gamepads. Select Add controller to discover one.":"No hay mandos conocidos. Selecciona Añadir mando para buscar uno.",
  "Native inventory":"Inventario nativo",
  "Player profiles":"Perfiles de jugador",
  "Native input inventory":"Inventario de entradas nativas",
  "Four-player tester":"Prueba de cuatro jugadores",
  "Configuration backup":"Copia de configuración",
  "Diagnostic report":"Informe de diagnóstico",
  "Add controller":"Añadir mando",
  "Bluetooth connected":"Bluetooth conectado",
  "Paired":"Emparejado",
  "Not paired":"No emparejado",
  "HID status unavailable":"Estado HID no disponible",
  "Native input present":"Entrada nativa presente",
  "Logical player":"Jugador lógico",
  "Working":"Procesando",
  "Disconnect":"Desconectar",
  "Connect":"Conectar",
  "Unpair":"Desemparejar",
  "Test input":"Probar controles",
  "Capabilities":"Capacidades",
  "Inspect USB pairing":"Inspeccionar emparejamiento USB",
  "Session identity only":"Identidad solo de sesión",
  "Reported address":"Dirección declarada",
  "Bluetooth cache unavailable; bond unknown":"Caché Bluetooth no disponible; vínculo desconocido",
  "Back to devices":"Volver a los dispositivos",
  "Pick a new device to sync with":"Selecciona un dispositivo para emparejar",
  "Ensure your device is in pairing mode to be discoverable by this tool, then select it in this list.":"Pon el dispositivo en modo de emparejamiento y selecciónalo en esta lista.",
  "Devices that you have already paired with this TV can be found in the previous screen":"Los dispositivos ya emparejados con este televisor aparecen en la pantalla anterior.",
  "For DualShock 3, connect a USB data cable first and use Inspect USB pairing on its dashboard card. Standard Bluetooth controllers should be put in their own pairing mode. USB-only controllers cannot be discovered by Bluetooth.":"Para DualShock 3, conecta primero un cable USB de datos y usa Inspeccionar emparejamiento USB en su tarjeta. Pon los mandos Bluetooth convencionales en su modo de emparejamiento. Los mandos solo USB no se detectan por Bluetooth.",
  "Searching":"Buscando",
  "Relaunch search":"Volver a buscar",
  "Pairing":"Emparejando",
  "Confirm that both devices show this code":"Confirma que ambos dispositivos muestran este código",
  "Enter this code on the controller":"Introduce este código en el mando",
  "Confirm":"Confirmar",
  "Reject":"Rechazar",
  "Cancel":"Cancelar",
  "Waiting":"Esperando",
  "Enter the controller PIN":"Introduce el PIN del mando",
  "Enter the six-digit passkey":"Introduce la clave de seis dígitos",
  "Pairing code":"Código de emparejamiento",
  "Use the keypad or a keyboard. Codes are not stored.":"Usa el teclado numérico o un teclado externo. Los códigos no se guardan.",
  "Digit":"Dígito",
  "Delete digit":"Borrar dígito",
  "Submit code":"Enviar código",
  "Could not pair":"No se pudo emparejar",
  "Got an error while trying to pair your device":"Se produjo un error al emparejar el dispositivo",
  "Sync a new device":"Emparejar otro dispositivo",
  "Successfully paired":"Emparejamiento completado:",
  "Bluetooth pairing and HID connection requested. Actual controller input has not been verified.":"Se solicitó el emparejamiento Bluetooth y la conexión HID. Todavía no se ha verificado la entrada real del mando.",
  "Reserve logical players 1–4. These preferences stay in this app; they do not change LEDs, Bluetooth bonds, or native game port order.":"Reserva los jugadores lógicos 1–4. Estas preferencias solo afectan a esta aplicación; no cambian los LED, los vínculos Bluetooth ni el orden de mandos en juegos nativos.",
  "Stored profiles could not be loaded. Existing data will not be overwritten unless you reset it.":"No se pudieron cargar los perfiles guardados. Los datos no se sobrescribirán salvo que los restablezcas.",
  "Confirm reset of stored profiles":"Confirmar restablecimiento de perfiles",
  "Reset stored profiles":"Restablecer perfiles guardados",
  "Cancel reset":"Cancelar restablecimiento",
  "Player":"Jugador",
  "Reserved · offline or identity uncertain":"Reservado · desconectado o identidad incierta",
  "Release player":"Liberar jugador",
  "Available":"Disponible",
  "Assign player":"Asignar jugador",
  "Select a controller":"Selecciona un mando",
  "No address-identified controllers available.":"No hay mandos identificados por dirección.",
  "Controllers with uncertain or session-only identities cannot reserve a persistent slot.":"Los mandos con identidad incierta o de sesión no pueden reservar un puesto permanente.",
  "USB and Bluetooth gamepad candidates reported by Linux. These entries may also appear in the Bluetooth dashboard; input and activation are not yet verified.":"Posibles mandos USB y Bluetooth detectados por Linux. Pueden aparecer también en el panel Bluetooth; la entrada y la activación aún no se han verificado.",
  "Refreshing":"Actualizando",
  "Refresh":"Actualizar",
  "No native gamepad candidates found.":"No se detectaron posibles mandos nativos.",
  "Unnamed controller":"Mando sin nombre",
  "Reported family":"Familia declarada"
} as const;
export type Message=keyof typeof spanish;
export function translate(language:Language,message:Message):string{
  return language==="es"?spanish[message]:message;
}
export function loadLanguage(storage:ProfileStorage):Language{
  try{return storage.getItem(LANGUAGE_KEY)==="es"?"es":"en";}catch(_){return "en";}
}
export function saveLanguage(storage:ProfileStorage,next:Language):void{
  if(next!=="en"&&next!=="es")throw new Error("Unsupported language");
  storage.setItem(LANGUAGE_KEY,next);
}
export const language=writable<Language>("en");
export const t=derived(language,($language)=>(message:Message)=>translate($language,message));
