const defaults = { width: 1920, height: 1080, fps: 30, monitor: 0, buffer_ms: 500, audio_offset_ms: 0 };
const controls = { width: 'width', height: 'height', fps: 'fps', monitor: 'monitor', buffer_ms: 'buffer', audio_offset_ms: 'offset' };
const sameSettings = (a, b) => Boolean(b && Object.keys(a).every(key => a[key] === b[key] || Object.is(a[key], b[key])));

// The form owns the loaded revision, the user's edits and any write awaiting acknowledgement.
export class CaptureSettings {
    #revision;
    #stored;
    #submitted;

    constructor(form, prefix, modes = []) {
        this.form = form;
        const field = key => document.getElementById(prefix + '-' + key);
        this.fields = Object.fromEntries(Object.entries(controls).filter(([, id]) => field(id)).map(([key, id]) => [key, field(id)]));
        this.resolution = field('resolution');
        this.customSize = field('custom-size');
        this.videoSettings = field('video-settings');
        this.audioDevice = field('audio-device');
        this.modes = modes;
        this.setDevices(null);
    }

    get mode() { return this.modes.find(input => input.checked)?.value; }
    get dirty() { return this.#stored !== undefined && !sameSettings(this.#read(), this.#stored); }
    get bufferBelowMinimum() { return this.fields.buffer_ms.validity.rangeUnderflow; }

    #read() {
        const values = Object.fromEntries(Object.entries(this.fields).map(([key, field]) =>
            [key, field.value === '' ? NaN : Number(field.value)]));
        values.monitor -= 1;
        if (this.audioDevice) values.audio_device = this.audioDevice.value;
        if (this.modes.length) values.output_mode = this.mode;
        return values;
    }

    #snapshotValues(snapshot) {
        const values = Object.fromEntries(Object.entries(defaults).filter(([key]) => this.fields[key]).map(([key, fallback]) =>
            [key, Number(snapshot.config?.[key] ?? fallback)]));
        if (this.audioDevice) values.audio_device = snapshot.config?.audio_device ?? 'legacy_a1';
        if (this.modes.length) values.output_mode = snapshot.config?.output_mode === 'audio_only' ? 'audio_only' : 'audio_video';
        return values;
    }

    sync(snapshot) {
        if (!snapshot?.revision || snapshot.revision === this.#revision) return;
        // A restart can fail after the write. Drop the draft once that exact write is visible.
        const acknowledged = this.#submitted && sameSettings(this.#read(), this.#submitted) &&
            sameSettings(this.#snapshotValues(snapshot), this.#submitted);
        if (!this.dirty || acknowledged) this.restore(snapshot);
    }

    restore(snapshot) {
        if (!snapshot?.revision) return;
        const values = this.#snapshotValues(snapshot);
        const fps = this.fields.fps;
        if (fps.tagName === 'SELECT') {
            fps.querySelectorAll('[data-custom]').forEach(option => option.remove());
            if (![...fps.options].some(option => Number(option.value) === values.fps)) {
                const option = new Option(values.fps + ' FPS', values.fps);
                option.dataset.custom = '';
                fps.add(option);
            }
        }
        for (const [key, field] of Object.entries(this.fields)) if (key !== 'monitor') field.value = values[key];
        this.selectDevice(this.fields.monitor, String(values.monitor + 1), '화면 ' + (values.monitor + 1));
        this.selectDevice(this.audioDevice, values.audio_device, '저장된 오디오 장치');
        const size = values.width + 'x' + values.height;
        this.resolution.value = [...this.resolution.options].some(option => option.value === size) ? size : 'custom';
        this.modes.forEach(input => { input.checked = input.value === values.output_mode; });
        this.#revision = snapshot.revision;
        this.#stored = this.#read();
        this.#submitted = undefined;
    }

    selectDevice(select, value, label) {
        if (!select) return;
        if (value && ![...select.options].some(option => option.value === value))
            select.add(new Option(label + ' · 연결 확인 필요', value));
        select.value = value;
    }

    setDevices(devices) {
        if (this.devices === devices) return;
        this.devices = devices;
        const monitor = this.fields.monitor;
        const selectedMonitor = monitor.value || '1';
        const selectedAudio = this.audioDevice?.value || 'legacy_a1';
        const monitors = devices?.monitors ?? Array.from({ length: 16 }, (_, index) => ({ index, label: '' }));
        monitor.replaceChildren(...monitors.filter(display => display.index < 16).map(display =>
            new Option(display.label ? `화면 ${display.index + 1} · ${display.label} (${display.width}×${display.height})` :
                '화면 ' + (display.index + 1), display.index + 1)));
        this.selectDevice(monitor, selectedMonitor, '화면 ' + selectedMonitor);
        if (!this.audioDevice) return;
        this.audioDevice.replaceChildren(
            new Option('기본 재생 장치 · 시스템 소리', 'default_output'),
            new Option('Voicemeeter A1 · 기존 방식', 'legacy_a1')
        );
        for (const [flow, label] of [['output', '재생 장치 · 시스템 소리'], ['input', '녹음 장치 · 마이크·가상 입력']]) {
            const group = document.createElement('optgroup');
            group.label = label;
            for (const audio of devices?.audio ?? [])
                if (audio.flow === flow) group.append(new Option(audio.label, audio.id));
            if (group.children.length) this.audioDevice.append(group);
        }
        this.selectDevice(monitor, selectedMonitor, '화면 ' + selectedMonitor);
        this.selectDevice(this.audioDevice, selectedAudio, '저장된 오디오 장치');
    }

    edit() {
        if (this.resolution.value !== 'custom') {
            [this.fields.width.value, this.fields.height.value] = this.resolution.value.split('x');
        }
    }

    isCurrent(snapshot) { return Boolean(snapshot?.revision && snapshot.revision === this.#revision); }

    async save(apply, write, latest) {
        if (!this.form.reportValidity()) return false;
        const draft = this.#read();
        const { output_mode: mode, ...values } = draft;
        this.#submitted = draft;
        const saved = await write({ values, revision: this.#revision, apply, ...(mode ? { mode } : {}) });
        this.sync(latest());
        return saved;
    }

    render(editable) {
        const audioOnly = this.mode === 'audio_only';
        const custom = this.resolution.value === 'custom';
        const videoDisabled = !editable || audioOnly;
        if (this.videoSettings) this.videoSettings.hidden = audioOnly;
        this.customSize.hidden = !custom;
        this.resolution.disabled = videoDisabled;
        this.fields.fps.disabled = videoDisabled;
        this.fields.monitor.disabled = videoDisabled;
        this.fields.monitor.closest('label').hidden = audioOnly;
        this.fields.width.disabled = videoDisabled || !custom;
        this.fields.height.disabled = videoDisabled || !custom;
        this.modes.forEach(input => { input.disabled = !editable; });
        if (this.audioDevice) this.audioDevice.disabled = !editable;
        const buffer = this.fields.buffer_ms;
        const offset = this.fields.audio_offset_ms;
        buffer.disabled = !editable;
        buffer.min = audioOnly ? '0' : '200';
        if (!offset) return;
        offset.disabled = !editable;
        const limit = Math.max(0, Number(buffer.value) - (audioOnly ? 0 : 100));
        offset.min = String(-limit);
        offset.max = String(limit);
    }
}
