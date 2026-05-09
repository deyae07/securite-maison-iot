package com.example.securitemaison;

import androidx.appcompat.app.AppCompatActivity;
import android.animation.ObjectAnimator;
import android.os.Bundle;
import android.view.View;
import android.widget.TextView;
import android.widget.Toast;

import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.mqtt3.Mqtt3AsyncClient;
import com.hivemq.client.mqtt.mqtt3.message.publish.Mqtt3Publish;

import java.nio.charset.StandardCharsets;
import java.util.UUID;

public class MainActivity extends AppCompatActivity {

    // ========================================
    // CONFIGURATION MQTT
    // ========================================
    private static final String MQTT_HOST     = "broker.hivemq.com";
    private static final String TOPIC_COMMANDE = "securite/ABC987/commande";
    private static final String TOPIC_STATUT   = "securite/ABC987/statut";
    private static final String TOPIC_ALARME   = "securite/ABC987/alarme";

    private Mqtt3AsyncClient mqttClient;
    private boolean mqttConnecte = false;

    // ========================================
    // VARIABLES APP
    // ========================================
    private String codeEnCours     = "";
    private String actionEnAttente = "";

    // ========================================
    // VUES
    // ========================================
    private TextView txtStatut, txtCode, txtAction, txtConnexion;
    private View     indicateur;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        txtStatut    = findViewById(R.id.txtStatut);
        txtCode      = findViewById(R.id.txtCode);
        txtAction    = findViewById(R.id.txtAction);
        txtConnexion = findViewById(R.id.txtIP);
        indicateur   = findViewById(R.id.indicateur);

        // Boutons d'action
        findViewById(R.id.btnArmer).setOnClickListener(v ->
                demanderAction("armer", "Armer le systeme"));
        findViewById(R.id.btnDesarmer).setOnClickListener(v ->
                demanderAction("desarmer", "Desarmer le systeme"));
        findViewById(R.id.btnOuvrir).setOnClickListener(v ->
                demanderAction("ouvrir", "Ouvrir la porte"));
        findViewById(R.id.btnFermer).setOnClickListener(v ->
                demanderAction("fermer", "Fermer la porte"));

        // Clavier numérique
        int[] ids  = {R.id.key1, R.id.key2, R.id.key3,
                R.id.key4, R.id.key5, R.id.key6,
                R.id.key7, R.id.key8, R.id.key9, R.id.key0};
        String[] v = {"1","2","3","4","5","6","7","8","9","0"};
        for (int i = 0; i < ids.length; i++) {
            final String val = v[i];
            findViewById(ids[i]).setOnClickListener(x -> ajouterChiffre(val));
        }

        findViewById(R.id.keyEffacer).setOnClickListener(x -> effacerCode());
        findViewById(R.id.keyValider).setOnClickListener(x -> validerCode());

        findViewById(R.id.btnConnectIP).setOnClickListener(x -> {
            if (!mqttConnecte) {
                connecterMQTT();
            } else {
                Toast.makeText(this, "Deja connecte au broker MQTT",
                        Toast.LENGTH_SHORT).show();
            }
        });

        connecterMQTT();
    }

    // ========================================
    // CONNEXION AU BROKER MQTT
    // ========================================
    private void connecterMQTT() {
        runOnUiThread(() -> {
            txtConnexion.setText("Connexion MQTT...");
            txtStatut.setText("Connexion...");
        });

        mqttClient = MqttClient.builder()
                .useMqttVersion3()
                .identifier("AndroidSecurite-" + UUID.randomUUID().toString().substring(0, 8))
                .serverHost(MQTT_HOST)
                .serverPort(1883)
                .buildAsync();

        mqttClient.connectWith()
                .cleanSession(true)
                .keepAlive(30)
                .send()
                .whenComplete((connAck, throwable) -> {
                    if (throwable != null) {
                        mqttConnecte = false;
                        runOnUiThread(() -> {
                            txtConnexion.setText("MQTT echec");
                            txtStatut.setText("Hors ligne");
                            indicateur.setBackgroundResource(R.drawable.cercle_rouge);
                            Toast.makeText(MainActivity.this,
                                    "Echec connexion MQTT",
                                    Toast.LENGTH_LONG).show();
                        });
                    } else {
                        mqttConnecte = true;
                        runOnUiThread(() -> {
                            txtConnexion.setText("MQTT connecte ✓");
                            Toast.makeText(MainActivity.this,
                                    "Connecte au broker MQTT !",
                                    Toast.LENGTH_SHORT).show();
                        });
                        sAbonner();
                    }
                });
    }

    // ========================================
    // S'ABONNER AUX TOPICS
    // ========================================
    private void sAbonner() {
        mqttClient.subscribeWith()
                .topicFilter(TOPIC_STATUT)
                .qos(com.hivemq.client.mqtt.datatypes.MqttQos.AT_MOST_ONCE)
                .callback(publish -> {
                    String msg = new String(publish.getPayloadAsBytes(), StandardCharsets.UTF_8);
                    runOnUiThread(() -> traiterMessage(TOPIC_STATUT, msg));
                })
                .send();

        mqttClient.subscribeWith()
                .topicFilter(TOPIC_ALARME)
                .qos(com.hivemq.client.mqtt.datatypes.MqttQos.AT_MOST_ONCE)
                .callback(publish -> {
                    String msg = new String(publish.getPayloadAsBytes(), StandardCharsets.UTF_8);
                    runOnUiThread(() -> traiterMessage(TOPIC_ALARME, msg));
                })
                .send();
    }

    // ========================================
    // TRAITER LES MESSAGES REÇUS
    // ========================================
    private void traiterMessage(String topic, String message) {
        mettreAJourStatut(message);
        if (message.contains("ALARME") || message.contains("Intrusion")) {
            Toast.makeText(this,
                    "⚠ ALERTE : " + message,
                    Toast.LENGTH_LONG).show();
        }
    }

    // ========================================
    // PUBLIER UNE COMMANDE
    // ========================================
    private void publierCommande(String commande, String code) {
        if (!mqttConnecte) {
            Toast.makeText(this,
                    "Non connecte au broker MQTT",
                    Toast.LENGTH_SHORT).show();
            return;
        }

        String payload = commande + ":" + code;

        mqttClient.publishWith()
                .topic(TOPIC_COMMANDE)
                .payload(payload.getBytes(StandardCharsets.UTF_8))
                .qos(com.hivemq.client.mqtt.datatypes.MqttQos.AT_LEAST_ONCE)
                .send()
                .whenComplete((publish, throwable) -> {
                    if (throwable != null) {
                        runOnUiThread(() -> Toast.makeText(this,
                                "Erreur envoi commande",
                                Toast.LENGTH_SHORT).show());
                    } else {
                        runOnUiThread(() -> Toast.makeText(this,
                                "Commande envoyee : " + commande,
                                Toast.LENGTH_SHORT).show());
                    }
                });
    }

    // ========================================
    // LOGIQUE CLAVIER PIN
    // ========================================
    private void demanderAction(String action, String libelle) {
        actionEnAttente = action;
        codeEnCours     = "";
        txtAction.setText(libelle + " — entrez le code PIN");
        txtCode.setText("- - - -");
    }

    private void ajouterChiffre(String chiffre) {
        if (codeEnCours.length() < 4) {
            codeEnCours += chiffre;
            StringBuilder affichage = new StringBuilder();
            for (int i = 0; i < 4; i++) {
                affichage.append(i < codeEnCours.length() ? "*" : "-");
                if (i < 3) affichage.append(" ");
            }
            txtCode.setText(affichage.toString());
        }
    }

    private void effacerCode() {
        codeEnCours     = "";
        actionEnAttente = "";
        txtCode.setText("- - - -");
        txtAction.setText("Selectionnez une action");
    }

    private void validerCode() {
        if (actionEnAttente.isEmpty()) {
            Toast.makeText(this,
                    "Selectionnez une action dabord",
                    Toast.LENGTH_SHORT).show();
            return;
        }
        if (codeEnCours.length() < 4) {
            Toast.makeText(this,
                    "Entrez les 4 chiffres du code",
                    Toast.LENGTH_SHORT).show();
            return;
        }
        publierCommande(actionEnAttente, codeEnCours);
        effacerCode();
    }

    // ========================================
    // MISE À JOUR INTERFACE
    // ========================================
    private void mettreAJourStatut(String statut) {
        txtStatut.setText(statut);

        if (statut.contains("ALARME") || statut.contains("Intrusion")) {
            indicateur.setBackgroundResource(R.drawable.cercle_rouge);
            animerIndicateur();
        } else if (statut.toLowerCase().contains("arme")
                && !statut.toLowerCase().contains("des")) {
            indicateur.setBackgroundResource(R.drawable.cercle_orange);
        } else {
            indicateur.setBackgroundResource(R.drawable.cercle_vert);
        }
    }

    private void animerIndicateur() {
        ObjectAnimator anim = ObjectAnimator.ofFloat(
                indicateur, "alpha", 1f, 0.1f);
        anim.setDuration(400);
        anim.setRepeatCount(8);
        anim.setRepeatMode(ObjectAnimator.REVERSE);
        anim.start();
    }

    // ========================================
    // NETTOYAGE
    // ========================================
    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (mqttClient != null) {
            mqttClient.disconnect();
        }
    }
}