// The Pages build and the live USB session use the same copy.
export const site = 'https://ragnarok22.github.io/mimo/';
export const socialImage = new URL('mimo-social.png', site).href;

export const locales = {
  en: {
    path: './', locale: 'en_US', language: 'English',
    title: 'Mimo USB Installer for Home Assistant | Waveshare 1.75C',
    description: 'Install Mimo, an open-source voice companion for Home Assistant, on the Waveshare ESP32-S3-Touch-AMOLED-1.75C via USB in desktop Chrome or Edge.',
    imageAlt: 'Mimo, an open-source voice companion for Home Assistant, smiles against a teal waveform.',
    guide: 'Setup guide', eyebrow: 'USB INSTALLER', headline: 'Install Mimo.',
    intro: 'Turn your Waveshare into a voice companion for Home Assistant. Connect it with a USB-C data cable to get started.',
    confirm: 'I have the 1.75C. I understand this erases all firmware, Wi-Fi and pairing settings.',
    cancel: 'Disconnect', connect: 'Connect device', need: 'Before installing',
    trouble: 'Device not listed?', next: 'After installation',
    before: 'Use Chrome or Edge on a computer. The 1.75 model without the C has different wiring. The installer checks the chip and flash capacity but cannot identify the enclosure. This experimental build is awaiting a physical board test. Back up your settings first.',
    retry: 'Close any serial monitor and try another data cable. Hold BOOT while reconnecting USB, release it, then choose the serial port again. Keep the cable connected until verification finishes.',
    after: 'Scan Mimo’s QR code on your phone. Choose your 2.4 GHz Wi-Fi network and add the discovered ESPHome device in Home Assistant. Configure an Assist pipeline for voice.',
    footer: 'Experimental firmware · USB only',
    noScript: 'Enable JavaScript to connect over USB.',
  },
  es: {
    path: './es/', locale: 'es_ES', language: 'Español',
    title: 'Instalador USB de Mimo para Home Assistant | Waveshare 1.75C',
    description: 'Instala Mimo por USB en la Waveshare ESP32-S3-Touch-AMOLED-1.75C desde Chrome o Edge y dale voz a Home Assistant con firmware de código abierto.',
    imageAlt: 'Mimo, asistente de voz de código abierto para Home Assistant, sonríe sobre una onda turquesa.',
    guide: 'Guía de configuración', eyebrow: 'INSTALADOR USB', headline: 'Instala Mimo.',
    intro: 'Convierte tu Waveshare en un asistente de voz para Home Assistant. Conecta la placa con un cable de datos USB-C para empezar.',
    confirm: 'Tengo la 1.75C. Entiendo que se borrarán todo el firmware, las redes Wi-Fi y los emparejamientos.',
    cancel: 'Desconectar', connect: 'Conectar dispositivo', need: 'Antes de instalar',
    trouble: '¿No aparece la placa?', next: 'Después de instalar',
    before: 'Usa Chrome o Edge en una computadora. La 1.75 sin la C tiene conexiones diferentes. El instalador comprueba el chip y la memoria, pero no puede identificar la carcasa. Este firmware experimental está pendiente de pruebas físicas. Guarda tus ajustes antes de continuar.',
    retry: 'Cierra el monitor serie y prueba otro cable de datos. Mantén pulsado BOOT al reconectar el USB, suéltalo y vuelve a elegir el puerto. Deja el cable conectado hasta que termine la verificación.',
    after: 'Escanea el QR de Mimo con tu teléfono, elige tu Wi-Fi de 2,4 GHz y añade el dispositivo ESPHome detectado en Home Assistant. Configura Assist para usar la voz.',
    footer: 'Firmware experimental · Solo USB',
    noScript: 'Activa JavaScript para conectar por USB.',
  },
};

export function page(lang) {
  const copy = locales[lang];
  const other = lang === 'en' ? 'es' : 'en';
  const canonical = new URL(copy.path, site).href;
  const schema = {
    '@context': 'https://schema.org',
    '@type': 'WebApplication',
    name: copy.title, description: copy.description, url: canonical, inLanguage: lang,
    image: socialImage, applicationCategory: 'UtilitiesApplication',
    browserRequirements: 'Web Serial (Chrome, Edge)', isAccessibleForFree: true,
  };
  return {
    ...copy, lang, canonical, socialImage, schema, other,
    root: lang === 'en' ? './' : '../',
    enUrl: site, esUrl: new URL(locales.es.path, site).href,
    otherLocale: locales[other].locale, otherLanguage: locales[other].language,
    otherLabel: other.toUpperCase(), otherPath: lang === 'en' ? './es/' : '../',
  };
}
