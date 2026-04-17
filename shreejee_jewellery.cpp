#include <iostream>
#include <iomanip>
using namespace std;

int main()
{
    string customerName;
    int categoryChoice, itemChoice;
    float weight, ratePerGram, price, labourCharge, totalLabour, gst, discount;
    float grandTotal = 0;
    char moreItems;

    // Store item details
    string items[100];
    float itemTotals[100];
    int index = 0;

    cout << "------------- DEVKRUPA JEWELLERS -------------\n\n";

    cout << "Enter Customer Name: ";
    getline(cin, customerName);

    do
    {
        cout << "\nSelect Jewelry Type:\n";
        cout << "1. Gold\n2. Silver\n3. Diamond\n";
        cout << "Enter choice: ";
        cin >> categoryChoice;

        string category, itemName;

        switch(categoryChoice)
        {
            case 1:
                category = "Gold";
                labourCharge = 550;
                cout << "Select Gold Item:\n";
                cout << "1. Ring\n2. Chain\n3. Necklace\n4. Bracelet\n5. Earrings\n6. Pendant\n";
                cin >> itemChoice;

                switch(itemChoice)
                {
                    case 1: itemName = "Gold Ring"; break;
                    case 2: itemName = "Gold Chain"; break;
                    case 3: itemName = "Gold Necklace"; break;
                    case 4: itemName = "Gold Bracelet"; break;
                    case 5: itemName = "Gold Earrings"; break;
                    case 6: itemName = "Gold Pendant"; break;
                    default: itemName = "Unknown";
                }
                break;

            case 2:
                category = "Silver";
                labourCharge = 300;
                cout << "Select Silver Item:\n";
                cout << "1. Ring\n2. Chain\n3. Anklet\n4. Bracelet\n5. Earrings\n6. Idol\n7. Payal\n";
                cin >> itemChoice;

                switch(itemChoice)
                {
                    case 1: itemName = "Silver Ring"; break;
                    case 2: itemName = "Silver Chain"; break;
                    case 3: itemName = "Silver Anklet"; break;
                    case 4: itemName = "Silver Bracelet"; break;
                    case 5: itemName = "Silver Earrings"; break;
                    case 6: itemName = "Silver Idol"; break;
                    case 7: itemName = "Silver Payal"; break;
                    default: itemName = "Unknown";
                }
                break;

            case 3:
                category = "Diamond";
                labourCharge = 800;
                cout << "Select Diamond Item:\n";
                cout << "1. Ring\n2. Necklace\n3. Bracelet\n4. Earrings\n5. Pendant\n6. Nose Pin\n";
                cin >> itemChoice;

                switch(itemChoice)
                {
                    case 1: itemName = "Diamond Ring"; break;
                    case 2: itemName = "Diamond Necklace"; break;
                    case 3: itemName = "Diamond Bracelet"; break;
                    case 4: itemName = "Diamond Earrings"; break;
                    case 5: itemName = "Diamond Pendant"; break;
                    case 6: itemName = "Diamond Nose Pin"; break;
                    default: itemName = "Unknown";
                }
                break;

            default:
                cout << "Invalid Category! Try again.\n";
                continue;
        }

        cout << "Enter Weight (grams): ";
        cin >> weight;

        cout << "Enter Rate per gram (Rs): ";
        cin >> ratePerGram;

        cout << "Enter Discount (Rs): ";
        cin >> discount;

        price = weight * ratePerGram;
        totalLabour = weight * labourCharge;
        gst = (price + totalLabour) * 0.18;
        float finalAmount = price + totalLabour + gst - discount;

        grandTotal += finalAmount;

        // Store item details
        items[index] = itemName;
        itemTotals[index] = finalAmount;
        index++;

        cout << fixed << setprecision(2);
        cout << "\n--- Item Added to Bill ---\n";
        cout << "Item: " << itemName << endl;
        cout << "Item Total: Rs " << finalAmount << endl;

        cout << "\nDo you want to buy another item? (y/n): ";
        cin >> moreItems;

    } while(moreItems == 'y' || moreItems == 'Y');

    // Final Bill
    cout << "\n\n================ FINAL BILL ================\n";
    cout << "Customer Name: " << customerName << endl;
    cout << "-------------------------------------------\n";

    cout << "Items Purchased:\n";
    for(int i = 0; i < index; i++)
    {
        cout << i+1 << ". " << items[i] << " - Rs " << fixed << setprecision(2) << itemTotals[i] << endl;
    }

    cout << "-------------------------------------------\n";
    cout << "Total Payable Amount: Rs " << fixed << setprecision(2) << grandTotal << endl;
    cout << "===========================================\n";
    cout << "\n-------- THANK YOU FOR VISITING --------\n";

    return 0;
}