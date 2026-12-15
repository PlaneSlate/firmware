"""One offline PlaneSlate application for firmware installation and USB SD packages."""
from pathlib import Path
import argparse
import hashlib
import json
import queue
import sys
import threading
import time
from sd_manager import Client, Package, upload, sha

PRODUCTS = {
    'mini_800': dict(label='PlaneSlate Mini · Waveshare 3.4 Zoll', chip='ESP32-P4', flash_mb=32,
                     min_revision=301, max_revision=399, boot_offset=0x2000, app_size=0x780000),
    'micro_360': dict(label='PlaneSlate Micro · Waveshare 1.85 Zoll', chip='ESP32-S3', flash_mb=16,
                      min_revision=0, max_revision=99, boot_offset=0, app_size=0x640000),
}


class Bundle:
    def __init__(self, root):
        self.root = Path(root).resolve()
        self.manifest = json.loads((self.root/'bundle.json').read_text(encoding='utf-8'))
        self.products = list(self.manifest.get('products', {}))
        if self.manifest.get('schema') != 1 or not self.products or not set(self.products) <= set(PRODUCTS):
            raise ValueError('Das Installationspaket ist unvollstaendig.')

    def file(self, entry):
        path = (self.root/entry['path']).resolve()
        if not path.is_relative_to(self.root) or not path.is_file():
            raise ValueError('Installationsdatei fehlt.')
        if path.stat().st_size != entry['bytes']:
            raise ValueError('Installationsdatei hat eine falsche Groesse.')
        with path.open('rb') as stream:
            digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != entry['sha256']:
            raise ValueError('Installationsdatei ist beschaedigt.')
        return path

    def firmware(self, product):
        if product not in self.products:
            raise ValueError('Dieses Produkt ist in diesem Installationspaket nicht freigegeben.')
        policy = PRODUCTS[product]
        entries = self.manifest['products'][product]['images']
        expected = {policy['boot_offset']: 0x8000-policy['boot_offset'],
                    0x8000: 0x1000, 0xe000: 0x2000, 0x10000: policy['app_size']}
        if len(entries) != 4 or {e['offset'] for e in entries} != set(expected):
            raise ValueError('Unzulaessiges Flash-Layout.')
        result = []
        for entry in entries:
            if not 0 < entry['bytes'] <= expected[entry['offset']]:
                raise ValueError('Firmware passt nicht in den vorgesehenen Speicherbereich.')
            result.append((entry['offset'], self.file(entry)))
        return sorted(result)

    def package(self, kind):
        return self.file(self.manifest['packages'][kind])


def check_hardware(product, chip, revision, flash_size):
    policy = PRODUCTS[product]
    if chip != policy['chip']:
        raise ValueError(f"Falsches Board: erwartet {policy['chip']}, erkannt {chip}. Es wurde nichts geschrieben.")
    if not policy['min_revision'] <= revision <= policy['max_revision']:
        raise ValueError('Diese Hardware-Revision wird von der enthaltenen Firmware nicht unterstuetzt.')
    if flash_size != f"{policy['flash_mb']}MB":
        raise ValueError('Die Flash-Groesse passt nicht zum ausgewaehlten Waveshare-Board.')


def flash_firmware(port, product, images, emit=lambda *args: None, commands=None):
    if commands is None:
        from esptool import cmds as commands
        from esptool.logger import TemplateLogger, log
        class Logger(TemplateLogger):
            def print(self, *args, **kwargs): emit('log', ' '.join(map(str, args)))
            def note(self, message): emit('log', message)
            def warning(self, message): emit('log', message)
            def error(self, message): emit('log', message)
            def stage(self, finish=False): pass
            def set_verbosity(self, verbosity): pass
            def progress_bar(self, cur_iter, total_iters, prefix='', suffix='', bar_length=30):
                emit('progress', 100*cur_iter/max(total_iters, 1))
        log.set_logger(Logger())
    esp = None
    try:
        emit('status', 'Board und Hardware-Revision werden geprueft …')
        esp = commands.detect_chip(port=port)
        # Reject an unexpected chip before touching its flash or running a stub.
        policy = PRODUCTS[product]
        if esp.CHIP_NAME != policy['chip']:
            raise ValueError(f"Bitte das richtige Board auswaehlen: erkannt wurde {esp.CHIP_NAME}.")
        revision = esp.get_chip_revision()
        if not policy['min_revision'] <= revision <= policy['max_revision']:
            raise ValueError('Diese Board-Revision benoetigt eine andere Firmware. Es wurde nichts geschrieben.')
        esp = commands.run_stub(esp)
        commands.attach_flash(esp)
        flash_size = commands.detect_flash_size(esp)
        check_hardware(product, esp.CHIP_NAME, revision, flash_size)
        # Never erase NVS. Check that saved settings survived the actual flash operation.
        before = esp.flash_md5sum(0x9000, 0x5000)
        esp.change_baud(460800)
        emit('status', 'Firmware wird uebertragen und geprueft. USB verbunden lassen …')
        emit('cancellable', False)
        commands.write_flash(esp, [(address, str(path)) for address, path in images],
                             flash_size='keep', flash_mode='keep', flash_freq='keep',
                             compress=True, erase_all=False, force=False)
        if before != esp.flash_md5sum(0x9000, 0x5000):
            raise RuntimeError('Die gespeicherten Einstellungen konnten nicht bestaetigt werden.')
        return dict(chip=esp.CHIP_NAME, revision=revision, flash_size=flash_size, settings_preserved=True)
    finally:
        if esp is not None:
            try:
                esp.hard_reset()
            finally:
                esp._port.close()


def normalize_serial(value):
    return ''.join(c for c in (value or '').upper() if c.isalnum())


def reconnect_port(original, serial_number, ports):
    """Never switch to an unrelated connected board after a USB reset."""
    if serial_number:
        matching = [p.device for p in ports if normalize_serial(p.serial_number) == normalize_serial(serial_number)]
        if len(matching) == 1:
            return matching[0]
        return None
    return original if any(p.device == original for p in ports) else None


def connect_application(port, serial_number, emit=lambda *args: None, timeout=120):
    from serial.tools import list_ports
    deadline = time.monotonic()+timeout
    emit('status', 'USB-Verbindung zu PlaneSlate wird hergestellt …')
    last_error = None
    while time.monotonic() < deadline:
        current = reconnect_port(port, serial_number, list_ports.comports())
        if current:
            client = None
            try:
                client = Client(current)
                info = client.call('info')
                if info.get('protocol') != 1:
                    raise RuntimeError('USB-SD-Verwaltung wird nicht unterstuetzt.')
                return client, info, current
            except Exception as error:
                last_error = error
                if client:
                    client.close()
        time.sleep(1)
    raise RuntimeError(f'USB-Verbindung noch nicht bereit. USB neu verbinden und erneut versuchen. {last_error or ""}')


def install(bundle, port, product, package_paths=(), flash=True, emit=lambda *args: None,
            cancelled=lambda: False, flasher=flash_firmware, connector=connect_application, serial_number=None, missing_reporting=None):
    if missing_reporting is not None and type(missing_reporting) is not bool:
        raise ValueError('Ungueltige Auswahl fuer Livery-Meldungen.')
    packages, client = [], None
    flashed = False
    try:
        if product not in bundle.products:
            raise ValueError('Dieses Produkt ist in diesem Installationspaket nicht freigegeben.')
        emit('status', 'Installationsdateien werden geprueft …')
        images = bundle.firmware(product) if flash else []
        for path in package_paths:
            packages.append(Package(path, lambda text: emit('status', text)))
        if len({p.kind for p in packages}) != len(packages):
            raise ValueError('Bitte nur ein Paket je Kategorie auswaehlen.')
        if cancelled():
            raise InterruptedError('Installation abgebrochen; nichts uebertragen.')
        result = {}
        if flash:
            emit('cancellable', False)
            result['firmware'] = flasher(port, product, images, emit)
            flashed = True
        client, info, current = connector(port, serial_number, emit)
        result['port'] = current
        if missing_reporting is not None:
            if type(missing_reporting) is not bool:
                raise ValueError('Ungueltige Auswahl fuer Livery-Meldungen.')
            reply = client.call('preferences', missing_reporting=missing_reporting)
            if reply.get('missing_reporting') is not missing_reporting:
                raise RuntimeError('Livery-Meldeauswahl wurde nicht bestaetigt.')
            result['missing_reporting'] = missing_reporting
        if packages and not info.get('sd'):
            raise RuntimeError('Keine SD-Karte erkannt. FAT32-Karte einsetzen und die Pakete im Reiter SD-Karte installieren.')
        emit('cancellable', bool(packages))
        for package in packages:
            emit('status', f"{'Liveries' if package.kind == 'library' else 'Karten'} installieren: {package.version}")
            emit('progress', 0)
            result[package.kind] = upload(client, package, lambda d, t: emit('progress', 100*d/max(t, 1)), cancelled,lambda message:emit('status',message))
        result['status'] = client.call('info')
        return result
    except Exception as error:
        if flashed:
            raise RuntimeError(f'Firmware ist installiert. Weitere Schritte: {error}') from error
        raise
    finally:
        if client:
            client.close()
        for package in packages:
            package.close()


def gui(bundle, smoke=False):
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    from serial.tools import list_ports
    root = tk.Tk()
    root.title('PlaneSlate Setup')
    root.geometry('820x730')
    root.minsize(780, 700)
    frame = ttk.Frame(root, padding=24)
    frame.pack(fill='both', expand=True)
    ttk.Label(frame, text='PlaneSlate installieren', font=('Segoe UI', 20)).pack(anchor='w')
    ttk.Label(frame, text='Firmware, Liveries und Karten · alles in einem Programm').pack(anchor='w', pady=(5, 18))
    row = ttk.Frame(frame)
    row.pack(fill='x')
    product = ttk.Combobox(row, values=[PRODUCTS[p]['label'] for p in bundle.products], state='readonly', width=43)
    product.current(0)
    product.pack(side='left')
    port = ttk.Combobox(row, state='readonly', width=12)
    port.pack(side='left', padx=8)
    ports = []
    def refresh():
        nonlocal ports
        ports = list(list_ports.comports())
        ports.sort(key=lambda p: p.vid != 0x303a)
        old = port.get()
        port['values'] = [p.device for p in ports]
        if ports:
            port.set(old if old in port['values'] else ports[0].device)
        else:
            port.set('')
    scan = ttk.Button(row, text='USB suchen', command=refresh)
    scan.pack(side='left')
    tabs = ttk.Notebook(frame)
    tabs.pack(fill='both', expand=True, pady=(18, 12))
    setup, sd = ttk.Frame(tabs, padding=18), ttk.Frame(tabs, padding=18)
    tabs.add(setup, text='Installation')
    tabs.add(sd, text='SD-Karte')
    ttk.Label(setup, text=f"Enthaltene Firmware: {bundle.manifest['version']}").pack(anchor='w')
    ttk.Label(setup, text='1. Passendes Waveshare-Board waehlen und per USB anschliessen.\n2. Fuer Liveries und Karten eine FAT32-SD-Karte ins Display einsetzen.\n3. Komplett installieren. Danach WLAN/Standort per QR-Code am Handy einrichten.',
              wraplength=665, justify='left').pack(anchor='w', pady=12)
    liveries, maps = tk.BooleanVar(value=True), tk.BooleanVar(value=True)
    livery_check = ttk.Checkbutton(setup, text='Mitgelieferte Liveries installieren', variable=liveries)
    livery_check.pack(anchor='w')
    map_check = ttk.Checkbutton(setup, text='Mitgeliefertes Offline-Kartenpaket installieren (begrenzte Abdeckung)', variable=maps)
    map_check.pack(anchor='w')
    ttk.Label(setup, text='Die SD-Karte bleibt im Display. Vorhandene WLAN-Einstellungen bleiben erhalten.', wraplength=665).pack(anchor='w', pady=10)
    ttk.Label(setup, text='Fehlende Liveries freiwillig melden?').pack(anchor='w')
    reporting = ttk.Combobox(setup, state='readonly', width=61, values=[
        'Bestehende Auswahl behalten (bei Erstinstallation: Aus)',
        'Ja, fehlende Liveries melden', 'Nein, keine Meldungen senden'])
    reporting.current(0)
    reporting.pack(anchor='w', pady=4)
    ttk.Label(setup, text='Nur Flugzeugtyp und Airline-ICAO; keine Standorte oder Flugverlaeufe.\nJe Kombination hoechstens alle 7 Tage. Spaeter im Setup aenderbar.\nEntwicklungsversion: Auswahl gespeichert; Versand noch nicht angebunden.', wraplength=665).pack(anchor='w', pady=(0, 10))
    buttons = ttk.Frame(setup)
    buttons.pack(anchor='w')
    complete = ttk.Button(buttons, text='Komplett installieren')
    complete.pack(side='left')
    firmware = ttk.Button(buttons, text='Nur Firmware')
    firmware.pack(side='left', padx=8)
    ttk.Label(sd, text='Pakete spaeter aktualisieren · ohne erneutes Flashen', font=('Segoe UI', 12)).pack(anchor='w', pady=(0, 12))
    sd_buttons = ttk.Frame(sd)
    sd_buttons.pack(anchor='w')
    status_button = ttk.Button(sd_buttons, text='SD-Status')
    status_button.pack(side='left')
    library_button = ttk.Button(sd_buttons, text='Enthaltene Liveries')
    library_button.pack(side='left', padx=8)
    maps_button = ttk.Button(sd_buttons, text='Enthaltene Karten')
    maps_button.pack(side='left')
    selected = tk.StringVar()
    def choose():
        path = filedialog.askopenfilename(title='PlaneSlate-Paket auswaehlen', filetypes=[('PlaneSlate-Paket', '*.zip')])
        if path:
            selected.set(path)
    pick = ttk.Button(sd, text='Anderes Paket auswaehlen …', command=choose)
    pick.pack(anchor='w', pady=(18, 4))
    ttk.Label(sd, textvariable=selected, wraplength=650).pack(anchor='w')
    custom = ttk.Button(sd, text='Ausgewaehltes Paket installieren')
    custom.pack(anchor='w', pady=8)
    diagnostic = ttk.Frame(tabs, padding=18)
    tabs.add(diagnostic, text='Dauertest')
    ttk.Label(diagnostic, text='72 Stunden lokal beobachten', font=('Segoe UI', 12)).pack(anchor='w')
    ttk.Label(diagnostic, text='PC wach lassen, Programm offen halten und im gleichen WLAN bleiben.\nErfasst Erreichbarkeit und Datenalter; keine Fluege, Standorte oder WLAN-Daten.\nNeustarts und Tracking-Verhalten werden damit nicht automatisch nachgewiesen.',
              wraplength=650, justify='left').pack(anchor='w', pady=12)
    address = ttk.Entry(diagnostic, width=42)
    address.insert(0, 'planeslate.local')
    address.pack(anchor='w')
    ttk.Label(diagnostic, text='Lokale IP-Adresse aus WiFi / WebUI am Mini').pack(anchor='w', pady=4)
    diagnose = ttk.Button(diagnostic, text='72-Stunden-Test starten …')
    diagnose.pack(anchor='w', pady=8)
    text = tk.StringVar(value='Bereit. Alle benoetigten Dateien sind enthalten; kein Download erforderlich.')
    ttk.Label(frame, textvariable=text, wraplength=720).pack(anchor='w')
    bar = ttk.Progressbar(frame, maximum=100)
    bar.pack(fill='x', pady=(8, 8))
    footer = ttk.Frame(frame)
    footer.pack(fill='x')
    progress_label = ttk.Label(footer, text='')
    progress_label.pack(side='left')
    cancel_flag = threading.Event()
    cancel = ttk.Button(footer, text='Abbrechen', state='disabled', command=cancel_flag.set)
    cancel.pack(side='right')
    def sources():
        from shutil import copyfile
        target = filedialog.asksaveasfilename(title='Lizenzen und Installer-Quellcode speichern', defaultextension='.zip', initialfile='PlaneSlate-Setup-Quellcode.zip')
        if target:
            copyfile(bundle.root/'sources.zip', target)
    source_button = ttk.Button(footer, text='Lizenzen / Quellcode', command=sources)
    source_button.pack(side='right', padx=8)
    controls = [reporting, scan, complete, firmware, status_button, library_button, maps_button, pick, custom, livery_check, map_check, source_button, diagnose, address]
    busy = False
    cancellable = False
    events = queue.Queue()
    def run_diagnostic():
        nonlocal busy, cancellable
        if busy:
            return
        from soak_monitor import monitor, status_url
        chosen_address = address.get().strip()
        try:
            status_url(chosen_address)
        except ValueError as error:
            messagebox.showinfo('Mini-Adresse', str(error))
            return
        parent = filedialog.askdirectory(title='Ordner fuer lokale Diagnose auswaehlen')
        if not parent:
            return
        from datetime import datetime
        folder = Path(parent)/('PlaneSlate-Test-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
        busy = cancellable = True
        cancel_flag.clear()
        for control in controls + [port, product]:
            control.configure(state='disabled')
        cancel.configure(state='normal')
        text.set('Dauertest wird gestartet …')
        def worker():
            try:
                result = monitor(chosen_address, folder, stop=cancel_flag, emit=lambda k,v: events.put((k,v)))
                state = 'beendet' if result['state'] == 'completed' else 'gestoppt'
                events.put(('done', f'Dauertest {state}. Bericht: {folder}. Ergebnis bitte auswerten; keine automatische Freigabe.'))
            except Exception as error:
                events.put(('done', f'Dauertest fehlgeschlagen: {error}'))
        threading.Thread(target=worker, daemon=True).start()
    diagnose.configure(command=run_diagnostic)
    def run(action):
        nonlocal busy
        if busy:
            return
        if not port.get():
            messagebox.showinfo('USB-Verbindung', 'Bitte Board anschliessen und USB suchen.')
            return
        if action == 'custom' and not selected.get():
            messagebox.showinfo('Paket', 'Bitte zuerst ein Paket auswaehlen.')
            return
        chosen_port = port.get()
        chosen_product = bundle.products[product.current()]
        serial_number = next((p.serial_number for p in ports if p.device == chosen_port), None)
        kinds = [k for k, checked in [('library', liveries.get()), ('maps', maps.get())] if checked] if action == 'complete' else ([action] if action in ('library', 'maps') else [])
        chosen_custom = selected.get()
        reporting_choice = [None, True, False][reporting.current()] if action in ('complete', 'firmware') else None
        busy = True
        cancel_flag.clear()
        for control in controls + [port, product]:
            control.configure(state='disabled')
        text.set('Installation wird vorbereitet …')
        bar['value'] = 0
        def worker():
            try:
                paths = [bundle.package(kind) for kind in kinds]
                if action == 'custom':
                    paths.append(Path(chosen_custom))
                result = install(bundle, chosen_port, chosen_product, paths, action in ('complete', 'firmware'),
                                 lambda k, v: events.put((k, v)), cancel_flag.is_set, serial_number=serial_number, missing_reporting=reporting_choice)
                events.put(('port', result['port']))
                if action == 'status':
                    status = result['status']
                    message = f"SD: {'bereit' if status.get('sd') else 'nicht erkannt'} · Liveries: {status.get('library', '—')} · Karten: {status.get('maps', '—')}"
                else:
                    message = 'Fertig. Firmware bzw. ausgewaehlte Pakete sind installiert. WLAN/Standort bei Bedarf ueber den QR-Code am Display einrichten.'
                events.put(('done', message))
            except Exception as error:
                events.put(('done', str(error)))
        threading.Thread(target=worker, daemon=True).start()
    for button, action in [(complete, 'complete'), (firmware, 'firmware'), (status_button, 'status'), (library_button, 'library'), (maps_button, 'maps'), (custom, 'custom')]:
        button.configure(command=lambda action=action: run(action))
    def poll():
        nonlocal busy, cancellable
        for _ in range(min(events.qsize(), 500)):
            kind, value = events.get_nowait()
            if kind == 'progress':
                bar['value'] = value
                progress_label.configure(text=f'{value:.1f} %')
            elif kind == 'status':
                text.set(value)
                bar['value'] = 0
                progress_label.configure(text='')
            elif kind == 'cancellable':
                cancellable = value
                cancel.configure(state='normal' if value else 'disabled')
            elif kind == 'port':
                port.set(value)
            elif kind == 'done':
                busy = cancellable = False
                text.set(value)
                for control in controls:
                    control.configure(state='normal')
                for control in (port, product, reporting):
                    control.configure(state='readonly')
                cancel.configure(state='disabled')
        root.after(100, poll)
    def close():
        if busy:
            if cancellable:
                cancel_flag.set()
                text.set('Abbruch angefordert. Bitte kurz warten.')
            else:
                text.set('Firmware-Installation laeuft. Bitte USB verbunden lassen und warten.')
        else:
            root.destroy()
    root.protocol('WM_DELETE_WINDOW', close)
    refresh()
    poll()
    if smoke:
        root.withdraw()
        root.after(500, root.destroy)
    root.mainloop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--resources', type=Path)
    parser.add_argument('--self-test', action='store_true')
    parser.add_argument('--port')
    parser.add_argument('--product', choices=list(PRODUCTS), default='mini_800')
    parser.add_argument('--action', choices=['status', 'firmware', 'complete'], default='status')
    parser.add_argument('--report', type=Path)
    parser.add_argument('--diagnostics-address')
    parser.add_argument('--diagnostics-dir', type=Path)
    parser.add_argument('--hours', type=float, default=72)
    parser.add_argument('--interval', type=float, default=60)
    args = parser.parse_args()
    root = args.resources or Path(getattr(sys, '_MEIPASS', Path(__file__).parent))/'installer-resources'
    bundle = Bundle(root)
    result = {}
    try:
        if args.diagnostics_address:
            from soak_monitor import monitor
            if not args.diagnostics_dir:
                raise ValueError('Diagnoseordner fehlt.')
            result = monitor(args.diagnostics_address, args.diagnostics_dir, args.hours, args.interval)
        elif args.self_test:
            for product in bundle.products:
                bundle.firmware(product)
            for kind in ('library', 'maps'):
                package = Package(bundle.package(kind))
                package.close()
            gui(bundle, smoke=True)
            result = {'self_test': 'passed'}
        elif args.port:
            from serial.tools import list_ports
            identity = next((p.serial_number for p in list_ports.comports() if p.device == args.port), None)
            paths = [bundle.package(k) for k in ('library', 'maps')] if args.action == 'complete' else []
            progress = {}
            def emit(kind, value):
                if args.report and kind in ('status', 'progress'):
                    if kind == 'progress':
                        value = int(value)
                    if progress.get(kind) != value:
                        progress[kind] = value
                        args.report.with_suffix('.progress.json').write_text(json.dumps(progress), encoding='utf-8')
            result = install(bundle, args.port, args.product, paths, args.action != 'status', emit=emit, serial_number=identity)
        else:
            gui(bundle)
    except Exception as error:
        result = {'error': str(error)}
        if not args.report:
            raise
    if args.report:
        args.report.write_text(json.dumps(result, indent=2), encoding='utf-8')
    return 1 if 'error' in result else 0


if __name__ == '__main__':
    raise SystemExit(main())
