// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.util.*;
import javax.crypto.*;
import javax.crypto.spec.GCMParameterSpec;

final class Hosts {
    private static final String ALIAS = "afardesk.hosts.v2";
    private static final String AUTOMATIC = "auto";
    private final Context context;
    private final SharedPreferences store;

    Hosts(Context context) {
        this.context = context;
        store = context.getSharedPreferences("paired_hosts", Context.MODE_PRIVATE);
    }

    boolean allowRelay() { return store.getBoolean("allow_relay", false); }
    void setAllowRelay(boolean allow) { store.edit().putBoolean("allow_relay", allow).apply(); }

    private static synchronized SecretKey key() throws Exception {
        KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
        ks.load(null);
        if (ks.containsAlias(ALIAS)) return (SecretKey) ks.getKey(ALIAS, null);
        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        generator.init(new KeyGenParameterSpec.Builder(ALIAS,
                KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
        return generator.generateKey();
    }

    static String idOf(String profile) {
        String[] fields = profile.split("[|]");
        return fields[fields.length - 2];
    }

    void save(String profile, String hostname) throws Exception {
        String[] fields = profile.split("[|]");
        String id = fields[fields.length - 2];
        String route = fields[0].equals("saved3") ? AUTOMATIC : fields[1];
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.ENCRYPT_MODE, key());
        cipher.updateAAD(id.getBytes(StandardCharsets.US_ASCII));
        byte[] encrypted = cipher.doFinal(profile.getBytes(StandardCharsets.US_ASCII));
        String data = Base64.encodeToString(cipher.getIV(), Base64.NO_WRAP) + "." +
                Base64.encodeToString(encrypted, Base64.NO_WRAP);
        SharedPreferences.Editor editor = store.edit().putString(id, data).putString("relay."+id, route);
        if (!hostname.isEmpty() && !store.contains("name."+id)) editor.putString("name."+id, hostname);
        if (!editor.commit())
            throw new java.io.IOException("Cannot save host");
    }

    String load(String id) throws Exception {
        String[] data = store.getString(id, "").split("[.]");
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, Base64.decode(data[0], Base64.DEFAULT)));
        cipher.updateAAD(id.getBytes(StandardCharsets.US_ASCII));
        return new String(cipher.doFinal(Base64.decode(data[1], Base64.DEFAULT)), StandardCharsets.US_ASCII);
    }

    List<String> ids() {
        List<String> ids = new ArrayList<>();
        for (String id : store.getAll().keySet()) if (id.matches("[0-9a-f]{64}")) ids.add(id);
        ids.sort(Comparator.comparingLong(this::lastConnected).reversed().thenComparing(this::name));
        return ids;
    }

    long lastConnected(String id) { return store.getLong("last."+id, 0); }
    void connected(String id) { store.edit().putLong("last."+id, System.currentTimeMillis()).apply(); }
    String name(String id) {
        String name = store.getString("name."+id, null);
        return name != null ? name : context.getString(R.string.computer_name, id.substring(0, 8));
    }
    String relay(String id) { return store.getString("relay."+id, ""); }
    boolean automatic(String id) {
        String route = relay(id);
        // Earlier releases stored the Chinese display label instead of a stable code.
        return AUTOMATIC.equals(route) || "自动连接".equals(route);
    }
    void rename(String id, String name) { store.edit().putString("name."+id, name).apply(); }
    void remove(String id) {
        store.edit().remove(id).remove("name."+id).remove("relay."+id).remove("last."+id).apply();
    }
}
