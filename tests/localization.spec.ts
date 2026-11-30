import {test,expect} from "@playwright/test";
import {loadLanguage,saveLanguage,translate,LANGUAGE_KEY} from "../app/src/lib/localization";
test("language preference is explicit, bounded and defaults to English",()=>{
  let value:string|null=null;
  const storage={getItem:(key:string)=>{expect(key).toBe(LANGUAGE_KEY);return value;},
    setItem:(key:string,next:string)=>{expect(key).toBe(LANGUAGE_KEY);value=next;}};
  expect(loadLanguage(storage)).toBe("en");
  saveLanguage(storage,"es");expect(loadLanguage(storage)).toBe("es");
  expect(translate("es","Add controller")).toBe("Añadir mando");
  expect(translate("en","Add controller")).toBe("Add controller");
  value="unsupported";expect(loadLanguage(storage)).toBe("en");
  expect(loadLanguage({...storage,getItem:()=>{throw new Error("storage");}})).toBe("en");
});
