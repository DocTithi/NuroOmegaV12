package com.sabrinatithi.nuroomega;

import android.app.Activity;
import android.os.Bundle;
import android.widget.TextView;
import android.view.Gravity;

public class MainActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        TextView tv = new TextView(this);
        tv.setText("Nuro Omega v12 (Original UCI Engine)\n\nReady for Chess for Android (by Aart Bik)!\n\n1. Open Chess for Android\n2. Long-press the chessboard\n3. Tap 'UCI and XBoard' -> 'Import Engine'\n4. Select 'Nuro Omega v12 (Original)'");
        tv.setTextSize(16f);
        tv.setPadding(48, 48, 48, 48);
        tv.setGravity(Gravity.CENTER);
        setContentView(tv);
    }
}
