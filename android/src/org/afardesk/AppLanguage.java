// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.app.Activity;
import android.app.LocaleManager;
import android.content.Context;
import android.content.res.Configuration;
import android.content.res.Resources;
import android.os.Build;
import android.os.LocaleList;
import java.util.Locale;

enum AppLanguage {
    SYSTEM("", R.string.follow_system),
    ENGLISH("en", R.string.language_english),
    CHINESE("zh-CN", R.string.language_chinese);

    private final String tag;
    final int label;

    AppLanguage(String tag, int label) {
        this.tag = tag;
        this.label = label;
    }

    static AppLanguage preference(Context context) {
        String tag;
        if (Build.VERSION.SDK_INT >= 33) {
            LocaleList locales = context.getSystemService(LocaleManager.class).getApplicationLocales();
            if (locales.isEmpty()) return SYSTEM;
            tag = locales.get(0).getLanguage();
        } else {
            tag = context.getSharedPreferences("ui", Context.MODE_PRIVATE).getString("language", "");
        }
        if (tag.isEmpty()) return SYSTEM;
        return "zh".equals(Locale.forLanguageTag(tag).getLanguage()) ? CHINESE : ENGLISH;
    }

    static Context localized(Context context) {
        AppLanguage selected = preference(context);
        Locale system = Build.VERSION.SDK_INT >= 33
                ? context.getSystemService(LocaleManager.class).getSystemLocales().get(0)
                : Resources.getSystem().getConfiguration().getLocales().get(0);
        // Match the primary language only. An unsupported language followed by
        // Chinese in Android's preference list must still default to English.
        boolean chinese = selected == CHINESE || (selected == SYSTEM && "zh".equals(system.getLanguage()));
        Locale target = chinese ? Locale.SIMPLIFIED_CHINESE :
                "en".equals(system.getLanguage()) ? system : Locale.ENGLISH;
        Configuration override = new Configuration();
        override.setLocale(target);
        return context.createConfigurationContext(override);
    }

    void apply(Activity activity) {
        if (this == preference(activity)) return;
        if (Build.VERSION.SDK_INT >= 33) {
            activity.getSystemService(LocaleManager.class).setApplicationLocales(LocaleList.forLanguageTags(tag));
        } else {
            activity.getSharedPreferences("ui", Context.MODE_PRIVATE).edit().putString("language", tag).apply();
            activity.recreate();
        }
    }
}
