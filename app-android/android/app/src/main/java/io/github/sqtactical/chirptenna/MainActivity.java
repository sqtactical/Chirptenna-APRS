package io.github.sqtactical.chirptenna;

import android.os.Bundle;
import androidx.activity.EdgeToEdge;
import com.getcapacitor.BridgeActivity;

public class MainActivity extends BridgeActivity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        registerPlugin(TcpSocketPlugin.class);  // TNC por TCP (WiFi)
        registerPlugin(LanFindPlugin.class);  // buscar equipos en la red
        registerPlugin(PhoneGpsPlugin.class);  // baliza automática
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
    }
}
