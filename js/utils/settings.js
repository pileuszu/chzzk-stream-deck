const CHAT_SETTING_FIELDS = {
    theme: 'theme-select', channelId: 'channel-id', maxMessages: 'max-messages',
    alignment: 'alignment', fadeTime: 'fade-time', maxNicknameLength: 'max-nickname-length',
    fontSize: 'font-size', opacity: 'opacity', fadeMask: 'fade-mask'
};

/** Saved chat state is shared through the server; localStorage is migration/cache only. */
class SettingsManager {
    constructor() {
        this.settings = { chat: { ...StreamDeckConfig.DEFAULT_SETTINGS } };
    }
    async request(method, body) {
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 6000);
        try {
            const response = await fetch('/api/chat/settings', { method, cache: 'no-store', signal: controller.signal,
                ...(body ? { headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) } : {}) });
            const result = await response.json();
            if (!response.ok || !result.success) throw new Error(result.error || '채팅 설정을 저장하지 못했습니다.');
            return result;
        } catch (error) {
            if (error.name === 'AbortError') throw new Error('채팅 설정 서버가 응답하지 않습니다. 다시 시도해 주세요.');
            throw error;
        } finally { clearTimeout(timer); }
    }
    async loadSettings() {
        let legacy;
        try { legacy = JSON.parse(localStorage.getItem('moduleSettings') || '{}').chat; } catch {}
        if (!legacy) {
            legacy = {};
            for (const [key, storage] of Object.entries(this.storageKeys())) {
                const value = localStorage.getItem(storage);
                if (value !== null) legacy[key] = value;
            }
        }
        this.settings.chat = StreamDeckConfig.migrateSettings(legacy);
        const result = await this.request('GET');
        const saved = result.initialized ? result : await this.request('POST',
            { initialize: true, settings: this.settings.chat });
        this.adopt(saved.settings);
    }
    adopt(settings) {
        this.settings.chat = StreamDeckConfig.validateSettings(settings);
        this.saveSettings();
        this.updateUI();
    }
    saveSettings() {
        localStorage.setItem('moduleSettings', JSON.stringify(this.settings));
        this.saveToLocalStorage(this.settings.chat);
    }
    getModuleSettings(moduleName) { return this.settings[moduleName] || {}; }
    updateModuleSettings(moduleName, newSettings) {
        this.settings[moduleName] = { ...this.settings[moduleName], ...newSettings };
        this.saveSettings();
    }
    updateUI() {
        const element = document.getElementById('chat-url');
        if (element) element.value = window.location.origin + '/chat-overlay.html';
    }
    loadModalSettings(moduleName) {
        if (moduleName !== 'chat') return;
        for (const [key, id] of Object.entries(CHAT_SETTING_FIELDS)) {
            const field = document.getElementById('chat-' + id);
            if (field.type === 'checkbox') field.checked = this.settings.chat[key];
            else field.value = this.settings.chat[key];
        }
    }
    #readChatSettings() {
        const fields = Object.fromEntries(Object.entries(CHAT_SETTING_FIELDS).map(([key, id]) => {
            const field = document.getElementById('chat-' + id);
            return [key, field.type === 'checkbox' ? field.checked : field.value];
        }));
        return StreamDeckConfig.validateSettings(fields, this.settings.chat);
    }
    hasChatChanges() {
        try {
            const draft = this.#readChatSettings();
            return Object.keys(CHAT_SETTING_FIELDS).some(key => draft[key] !== this.settings.chat[key]);
        } catch { return true; }
    }
    async saveModalSettings(moduleName) {
        if (moduleName !== 'chat') return;
        const result = await this.request('POST', this.#readChatSettings());
        this.adopt(result.settings);
        return result.settings;
    }
    storageKeys() {
        return { theme: 'chat-theme', channelId: 'chat-channel-id', maxMessages: 'chat-max-messages',
            alignment: 'chat-alignment', fadeTime: 'chat-fade-time', maxNicknameLength: 'chat-max-nickname-length' };
    }
    saveToLocalStorage(settings) {
        for (const [key, storage] of Object.entries(this.storageKeys())) localStorage.setItem(storage, String(settings[key]));
        window.dispatchEvent(new Event('chatSettingsChanged'));
    }
}
